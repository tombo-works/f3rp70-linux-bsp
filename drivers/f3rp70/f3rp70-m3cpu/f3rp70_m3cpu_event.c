// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/bitops.h>
#include <linux/build_bug.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/msg.h>

#include "f3rp70_m3cpu_internal.h"

static_assert(F3RP70_M3CPU_COM_SIZE == F3RP70_BUS_COM_SIZE);
static_assert(F3RP70_M3CPU_DCA_BASE == F3RP70_BUS_CPU_DCA_BASE);
static_assert(F3RP70_M3CPU_DCA_STRIDE == F3RP70_BUS_CPU_DCA_STRIDE);
static_assert(F3RP70_M3CPU_DCA_PUSH == F3RP70_BUS_CPU_DCA_PUSH);
static_assert(F3RP70_M3CPU_DCA_POP == F3RP70_BUS_CPU_DCA_POP);

void __f3rp70_m3cpu_event_mask_irq_locked(struct f3rp70_m3cpu *cpu)
{
	/*
	 * Must use _nosync: called from the IRQ thread itself and under
	 * cpu->lock (remove() synchronizes after dropping cpu->lock).
	 */
	if (cpu->irq >= 0 && cpu->irq_enabled) {
		disable_irq_nosync(cpu->irq);
		cpu->irq_enabled = false;
	}
}

void __f3rp70_m3cpu_event_update_irq_locked(struct f3rp70_m3cpu *cpu)
{
	/*
	 * Keep SPI 31 unmasked while healthy (matching 4.14) so signals for
	 * unregistered slots are continuously drained and never wedge the
	 * 238-byte DCA ring or deliver stale events upon later ENABLE.
	 */
	if (!cpu->removing && !cpu->ring_state.error && cpu->irq >= 0) {
		if (!cpu->irq_enabled) {
			cpu->irq_enabled = true;
			enable_irq(cpu->irq);
		}
	} else {
		__f3rp70_m3cpu_event_mask_irq_locked(cpu);
	}
}

void __f3rp70_m3cpu_event_wake_all_cmds_locked(struct f3rp70_m3cpu *cpu)
{
	unsigned int i;

	for (i = 0; i < F3RP70_M3CPU_SLOTS; i++) {
		atomic_inc(&cpu->cmd_seq[i]);
		wake_up_all(&cpu->cmd_wq[i]);
	}
}

static void f3rp70_m3cpu_event_report_error(struct f3rp70_m3cpu *cpu,
					    int error,
					    enum f3rp70_m3cpu_ring_stage stage,
					    unsigned int ring)
{
	int err_led;

	cpu->failures++;
	if (cpu->syshw) {
		err_led = f3rp70_syshw_update_leds(cpu->syshw,
						   BIT(F3RP70_SYSHW_LED_ERR),
						   BIT(F3RP70_SYSHW_LED_ERR));
		if (err_led)
			dev_err(cpu->dev,
				"CPU ERR LED update failed: %d (original=%d)\n",
				err_led, error);
	}
	dev_err(cpu->dev, "CPU failure error=%d stage=%u ring=%u failures=%llu\n",
		error, stage, ring, cpu->failures);
	__f3rp70_m3cpu_event_mask_irq_locked(cpu);
	__f3rp70_m3cpu_event_wake_all_cmds_locked(cpu);
}

static void f3rp70_m3cpu_event_ring_failed(void *context, int error,
					   enum f3rp70_m3cpu_ring_stage stage,
					   unsigned int ring)
{
	f3rp70_m3cpu_event_report_error(context, error, stage, ring);
}

static int f3rp70_m3cpu_event_read_ring(struct f3rp70_m3cpu *cpu,
					unsigned int index,
					struct f3rp70_m3cpu_event_ring *ring)
{
	unsigned int base = F3RP70_M3CPU_DCA_BASE +
			    index * F3RP70_M3CPU_DCA_STRIDE;
	int ret;

	ret = f3rp70_bus_cpu_read16(cpu->bus, base + F3RP70_M3CPU_DCA_NUMBER,
				    &ring->number);
	if (!ret)
		ret = f3rp70_bus_cpu_read16(cpu->bus,
					    base + F3RP70_M3CPU_DCA_START,
					    &ring->start);
	if (!ret)
		ret = f3rp70_bus_cpu_read16(cpu->bus,
					    base + F3RP70_M3CPU_DCA_END,
					    &ring->end);
	if (!ret)
		ret = f3rp70_bus_cpu_read16(cpu->bus,
					    base + F3RP70_M3CPU_DCA_PUSH,
					    &ring->push);
	if (!ret)
		ret = f3rp70_bus_cpu_read16(cpu->bus,
					    base + F3RP70_M3CPU_DCA_POP,
					    &ring->pop);
	return ret;
}

static int f3rp70_m3cpu_event_snapshot(void *context,
				       struct f3rp70_m3cpu_event_ring rings[F3RP70_M3CPU_RINGS])
{
	struct f3rp70_m3cpu *cpu = context;
	unsigned int i;
	int ret;

	for (i = 0; i < F3RP70_M3CPU_RINGS; i++) {
		ret = f3rp70_m3cpu_event_read_ring(cpu, i, &rings[i]);
		if (ret)
			return ret;
	}
	return 0;
}

static int f3rp70_m3cpu_event_read_byte(void *context, unsigned int offset,
					unsigned char *value)
{
	struct f3rp70_m3cpu *cpu = context;

	return f3rp70_bus_cpu_read8(cpu->bus, offset, value);
}

static int f3rp70_m3cpu_event_publish_pop(void *context, unsigned int ring,
					  u16 pop)
{
	struct f3rp70_m3cpu *cpu = context;
	unsigned int off = F3RP70_M3CPU_DCA_BASE +
			   ring * F3RP70_M3CPU_DCA_STRIDE +
			   F3RP70_M3CPU_DCA_POP;

	return f3rp70_bus_cpu_write16(cpu->bus, off, pop);
}

static long f3rp70_m3cpu_event_msgsnd(void *context, int qid, long type,
				      const void *text, size_t size)
{
	struct f3rp70_m3cpu *cpu = context;
	long ret = f3rp70_do_msgsnd(qid, type, text, size);

	if (!ret) {
		cpu->sndcnt++;
		return 0;
	}

	cpu->failures++;
	dev_warn_ratelimited(cpu->dev,
			     "CPU notify msgsnd failed: qid=%d err=%ld\n",
			     qid, ret);
	/* Keep draining so a full or closed user queue does not wedge the ring. */
	return 0;
}

static int f3rp70_m3cpu_event_handle(void *context,
				     enum f3rp70_m3cpu_event_kind kind,
				     unsigned int ring,
				     const unsigned char *event, size_t size)
{
	struct f3rp70_m3cpu *cpu = context;
	const struct f3rp70_m3cpu_sender sender = {
		.context = cpu,
		.send = f3rp70_m3cpu_event_msgsnd,
	};
	unsigned int slot;

	/*
	 * DCA rings 0..3 carry subunit events (0x04/0x00) per slot 1..4,
	 * while rings 4..7 carry peer CPU events (COD_MEND 0x91/0x01 and
	 * SIGNAL 0x80/0x03) indexed by F3RP70_M3CPU_SLOTS + src_slot - 1.
	 */
	if (kind == F3RP70_M3CPU_EVENT_SUBUNIT && ring < F3RP70_M3CPU_SLOTS) {
		atomic_set(&cpu->pending_subunit_sync, 1);
		if (!cpu->removing)
			schedule_work(&cpu->subunit_sync_work);
		return 0;
	}
	if (kind == F3RP70_M3CPU_EVENT_COMMAND_END &&
	    ring >= F3RP70_M3CPU_SLOTS) {
		slot = ring - F3RP70_M3CPU_SLOTS + 1;
		atomic_inc(&cpu->cmd_seq[slot - 1]);
		wake_up_all(&cpu->cmd_wq[slot - 1]);
		return 0;
	}
	if (kind != F3RP70_M3CPU_EVENT_SIGNAL || ring < F3RP70_M3CPU_SLOTS) {
		dev_warn_ratelimited(cpu->dev,
				     "ignoring unsupported CPU event: kind=%u ring=%u len=%zu\n",
				     kind, ring, size);
		return 0;
	}
	slot = ring - F3RP70_M3CPU_SLOTS + 1;
	return f3rp70_m3cpu_signal_notify(cpu->qid[slot - 1], slot,
					  event, size, &sender);
}

int __f3rp70_m3cpu_event_register(struct f3rp70_m3cpu *cpu, unsigned int slot,
				  bool enable, int qid)
{
	struct f3rp70_bus_module_info mod;
	int target_qid, ret;

	if (slot < 1 || slot > F3RP70_M3CPU_SLOTS)
		return -F3RP70_M3CPU_ERR_INVALID_SLOT;
	if (enable && qid < 0)
		return -EINVAL;
	if (enable && cpu->ring_state.error)
		return cpu->ring_state.error == -ENODEV ?
		       -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;

	ret = f3rp70_bus_read_modules(cpu->bus, 0, slot, 1, &mod);
	if (ret)
		return ret;
	if (!mod.type)
		return -F3RP70_M3CPU_ERR_MODULE_NOT_FOUND;
	if ((mod.type & F3RP70_M3CPU_MOD_TYPE_MASK) !=
	    F3RP70_M3CPU_MOD_TYPE_CPU)
		return -F3RP70_M3CPU_ERR_INVALID_MODULE;

	target_qid = enable ? qid : -1;
	ret = f3rp70_bus_cpu_set_irq_table(cpu->bus, slot, target_qid);
	if (ret)
		return ret;
	cpu->qid[slot - 1] = target_qid;
	__f3rp70_m3cpu_event_update_irq_locked(cpu);
	return 0;
}

static int f3rp70_m3cpu_event_send_local(struct f3rp70_m3cpu *cpu,
					 unsigned int ring_idx,
					 const unsigned char *packet,
					 unsigned int size)
{
	struct f3rp70_m3cpu_event_ring ring;
	struct f3rp70_m3cpu_event_push_plan plan;
	unsigned int i;
	int ret;

	ret = f3rp70_m3cpu_event_read_ring(cpu, ring_idx, &ring);
	if (ret)
		return ret;
	if (!f3rp70_m3cpu_event_ring_valid(&ring, ring_idx))
		return -EINVAL;
	ret = f3rp70_m3cpu_event_ring_plan_push(&ring, size, &plan);
	if (ret)
		return ret;

	for (i = 0; i < plan.first_bytes; i++) {
		ret = f3rp70_bus_cpu_write8(cpu->bus, plan.first_offset + i,
					    packet[i]);
		if (ret)
			return ret;
	}
	for (i = 0; i < plan.second_bytes; i++) {
		ret = f3rp70_bus_cpu_write8(cpu->bus, plan.second_offset + i,
					    packet[plan.first_bytes + i]);
		if (ret)
			return ret;
	}
	return f3rp70_bus_cpu_write16(cpu->bus,
				      F3RP70_M3CPU_DCA_BASE +
				      ring_idx * F3RP70_M3CPU_DCA_STRIDE +
				      F3RP70_M3CPU_DCA_PUSH,
				      plan.next_push);
}

#define F3RP70_M3CPU_DCA_HDR_WORDS	4U

static int f3rp70_m3cpu_event_send_remote(struct f3rp70_m3cpu *cpu,
					  unsigned int target_slot,
					  unsigned int ring_idx,
					  const unsigned char *packet,
					  unsigned int size)
{
	struct f3rp70_m3cpu_event_ring ring;
	struct f3rp70_m3cpu_event_push_plan plan;
	u16 words[F3RP70_M3CPU_SIGNAL_SIZE / F3RP70_BUS_WORD_BYTES];
	u16 hdr[F3RP70_M3CPU_DCA_HDR_WORDS];
	u16 comaptr = 0;
	unsigned int comaptr_off, dca_base;
	unsigned int i, w1, w2, word_count;
	int ret;

	if (!size || (size & 1U) || size > sizeof(words) ||
	    ring_idx >= F3RP70_M3CPU_RINGS)
		return -EINVAL;

	/*
	 * Resolve remote DCA base from target cmi.comaptr[ring_idx] so both
	 * F3RP70 and heterogeneous sequence CPUs (e.g. F3SPxx) are supported.
	 */
	comaptr_off = F3RP70_BUS_CPU_CMI_BASE + F3RP70_BUS_CPU_CMI_COMAPTR_OFF +
		      ring_idx * F3RP70_BUS_WORD_BYTES;
	ret = f3rp70_bus_cpu_remote_read16(cpu->bus, target_slot, comaptr_off,
					   &comaptr, 1);
	if (ret)
		return ret;
	dca_base = comaptr;
	if (!dca_base || (dca_base & 1U) ||
	    dca_base + F3RP70_M3CPU_DCA_PAYLOAD >= F3RP70_BUS_COM_SIZE)
		return -EPROTO;

	ret = f3rp70_bus_cpu_remote_read16(cpu->bus, target_slot,
					   dca_base + F3RP70_M3CPU_DCA_NUMBER,
					   &ring.number, 1);
	if (ret)
		return ret;
	ret = f3rp70_bus_cpu_remote_read16(cpu->bus, target_slot,
					   dca_base + F3RP70_M3CPU_DCA_START,
					   hdr, ARRAY_SIZE(hdr));
	if (ret)
		return ret;
	ring.start = hdr[0];
	ring.end = hdr[1];
	ring.push = hdr[2];
	ring.pop = hdr[3];

	if (!f3rp70_m3cpu_event_ring_valid_remote(&ring, ring_idx, dca_base))
		return -EINVAL;
	ret = f3rp70_m3cpu_event_ring_plan_push(&ring, size, &plan);
	if (ret)
		return ret;

	word_count = size / F3RP70_BUS_WORD_BYTES;
	for (i = 0; i < word_count; i++)
		words[i] = (u16)packet[i * F3RP70_BUS_WORD_BYTES] |
			   ((u16)packet[i * F3RP70_BUS_WORD_BYTES + 1U] << 8);

	w1 = plan.first_bytes / F3RP70_BUS_WORD_BYTES;
	w2 = plan.second_bytes / F3RP70_BUS_WORD_BYTES;
	ret = f3rp70_bus_cpu_remote_write16(cpu->bus, target_slot,
					    plan.first_offset, words, w1);
	if (ret)
		return ret;
	if (w2) {
		ret = f3rp70_bus_cpu_remote_write16(cpu->bus, target_slot,
						    plan.second_offset,
						    words + w1, w2);
		if (ret)
			return ret;
	}
	return f3rp70_bus_cpu_remote_write16(cpu->bus, target_slot,
					     dca_base + F3RP70_M3CPU_DCA_PUSH,
					     &plan.next_push, 1);
}

static int f3rp70_m3cpu_event_push_and_signal(struct f3rp70_m3cpu *cpu,
					      const struct f3rp70_bus_system *sys,
					      unsigned int target_slot,
					      unsigned int ring_idx,
					      const unsigned char *packet,
					      unsigned int size)
{
	int ret;

	if (target_slot == sys->self_slot)
		ret = f3rp70_m3cpu_event_send_local(cpu, ring_idx, packet,
						    size);
	else
		ret = f3rp70_m3cpu_event_send_remote(cpu, target_slot, ring_idx,
						     packet, size);
	if (ret)
		return ret;
	return f3rp70_bus_cpu_signal_slot(cpu->bus, target_slot);
}

int __f3rp70_m3cpu_event_send(struct f3rp70_m3cpu *cpu,
			      const struct m3cpu_notify_signal *signal)
{
	unsigned char packet[F3RP70_M3CPU_SIGNAL_SIZE];
	struct f3rp70_bus_system sys;
	unsigned int target_slot;
	int ret;

	if (cpu->ring_state.error)
		return cpu->ring_state.error == -ENODEV ?
		       -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
	if (signal->slot < 1 || signal->slot > (int)F3RP70_M3CPU_SLOTS)
		return -F3RP70_M3CPU_ERR_INVALID_SLOT;

	ret = f3rp70_bus_get_system(cpu->bus, &sys);
	if (ret)
		return ret;

	target_slot = (unsigned int)signal->slot;
	if (target_slot != sys.self_slot && !sys.cpuad[target_slot - 1])
		return -F3RP70_M3CPU_ERR_MODULE_NOT_FOUND;

	/* Legacy 4.14 stores target slot in signal byte 5 (tmp.unit = sig->slot). */
	f3rp70_m3cpu_signal_encode(target_slot, signal->name, signal->data,
				   packet);
	ret = f3rp70_m3cpu_event_push_and_signal(cpu, &sys, target_slot,
						 F3RP70_M3CPU_SLOTS +
						 sys.self_slot - 1U,
						 packet, sizeof(packet));
	if (ret && ret != -ENODEV && ret != -EBUSY)
		ret = -F3RP70_M3CPU_ERR_INTERNAL;
	return ret;
}

int __f3rp70_m3cpu_event_send_mcom(struct f3rp70_m3cpu *cpu,
				   unsigned int target_slot, u16 req_id)
{
	unsigned char packet[F3RP70_M3CPU_MCOM_EVENT_SIZE];
	struct f3rp70_bus_system sys;
	int ret;

	if (cpu->ring_state.error)
		return cpu->ring_state.error == -ENODEV ?
		       -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
	if (target_slot < 1U || target_slot > F3RP70_M3CPU_SLOTS)
		return -EINVAL;

	ret = f3rp70_bus_get_system(cpu->bus, &sys);
	if (ret)
		return ret;

	if (target_slot != sys.self_slot && !sys.cpuad[target_slot - 1U])
		return -ENXIO;

	f3rp70_m3cpu_signal_encode_mcom(sys.self_slot, req_id, packet);
	return f3rp70_m3cpu_event_push_and_signal(cpu, &sys, target_slot,
						  F3RP70_M3CPU_SLOTS +
						  sys.self_slot - 1U,
						  packet, sizeof(packet));
}

int __f3rp70_m3cpu_event_iot_notify(struct notifier_block *nb,
				    unsigned long unit_mask, void *data)
{
	struct f3rp70_m3cpu *cpu = container_of(nb, struct f3rp70_m3cpu,
						iot_nb);
	struct f3rp70_bus_system sys;
	unsigned int unit, slot;
	int ret;

	(void)data;
	mutex_lock(&cpu->lock);
	if (cpu->removing || cpu->ring_state.error)
		goto unlock;
	if (f3rp70_bus_get_system(cpu->bus, &sys) ||
	    sys.cpuno != F3RP70_BUS_PRIMARY_CPUNO)
		goto unlock;

	for (unit = 1U; unit < F3RP70_BUS_UNITS; unit++) {
		unsigned char packet[F3RP70_M3CPU_SUBUNIT_EVENT_SIZE];

		if (!(unit_mask & BIT(unit)))
			continue;
		f3rp70_m3cpu_signal_encode_subunit(unit, packet);
		for (slot = 2U; slot <= F3RP70_M3CPU_SLOTS; slot++) {
			if (!sys.cpuad[slot - 1U])
				continue;
			/* Legacy writeCpuEvent(type=0): system ring = self_slot - 1. */
			ret = f3rp70_m3cpu_event_push_and_signal(cpu, &sys,
								 slot,
								 sys.self_slot - 1U,
								 packet,
								 sizeof(packet));
			if (ret)
				dev_warn_ratelimited(cpu->dev,
						     "COD_SUBU notify failed slot=%u unit=%u err=%d\n",
						     slot, unit, ret);
		}
	}
unlock:
	mutex_unlock(&cpu->lock);
	return NOTIFY_OK;
}

void __f3rp70_m3cpu_event_subunit_sync_work(struct work_struct *work)
{
	struct f3rp70_m3cpu *cpu = container_of(work, struct f3rp70_m3cpu,
						subunit_sync_work);
	bool changed = false;
	int ret;

	if (!atomic_xchg(&cpu->pending_subunit_sync, 0))
		return;
	ret = f3rp70_bus_subunit_sync_addon(cpu->bus, 0U, &changed);
	if (ret && ret != -ENODEV && ret != -EACCES)
		dev_warn_ratelimited(cpu->dev,
				     "add-on subunit IOT sync failed: %d\n",
				     ret);
}

void __f3rp70_m3cpu_event_stop(struct f3rp70_m3cpu *cpu)
{
	unsigned int i;
	int ret;

	/*
	 * Unregister IOT notifier outside cpu->lock to preserve lock order
	 * (iot_notifier rwsem -> cpu->lock) and wait for active callbacks.
	 */
	if (cpu->iot_nb_registered) {
		f3rp70_bus_unregister_iot_notifier(cpu->bus, &cpu->iot_nb);
		cpu->iot_nb_registered = false;
	}

	mutex_lock(&cpu->lock);
	WRITE_ONCE(cpu->removing, true);
	__f3rp70_m3cpu_event_mask_irq_locked(cpu);
	__f3rp70_m3cpu_event_wake_all_cmds_locked(cpu);
	for (i = 0; i < F3RP70_M3CPU_SLOTS; i++) {
		if (cpu->qid[i] >= 0) {
			ret = f3rp70_bus_cpu_set_irq_table(cpu->bus, i + 1, -1);
			if (ret)
				dev_warn(cpu->dev,
					 "CPU IRQ table clear failed: slot=%u err=%d\n",
					 i + 1, ret);
			cpu->qid[i] = -1;
		}
	}
	mutex_unlock(&cpu->lock);
	if (cpu->irq >= 0)
		synchronize_irq(cpu->irq);
	cancel_work_sync(&cpu->subunit_sync_work);
}

irqreturn_t __f3rp70_m3cpu_event_irq_thread(int irq, void *context)
{
	struct f3rp70_m3cpu *cpu = context;
	const struct f3rp70_m3cpu_event_ring_ops ops = {
		.context = cpu,
		.snapshot = f3rp70_m3cpu_event_snapshot,
		.read = f3rp70_m3cpu_event_read_byte,
		.handle = f3rp70_m3cpu_event_handle,
		.publish_pop = f3rp70_m3cpu_event_publish_pop,
		.failed = f3rp70_m3cpu_event_ring_failed,
	};
	irqreturn_t handled = IRQ_NONE;
	int ret;

	mutex_lock(&cpu->lock);
	if (cpu->removing || !cpu->irq_enabled) {
		__f3rp70_m3cpu_event_mask_irq_locked(cpu);
		goto unlock;
	}

	handled = IRQ_HANDLED;
	/* Acknowledge all 4 legacy CPU IRQ lanes before draining rings. */
	ret = f3rp70_bus_cpu_ack(cpu->bus);
	if (ret) {
		WRITE_ONCE(cpu->ring_state.error, ret);
		f3rp70_m3cpu_event_report_error(cpu, ret,
						F3RP70_M3CPU_RING_SNAPSHOT_ERROR,
						F3RP70_M3CPU_RINGS);
		goto unlock;
	}

	f3rp70_m3cpu_event_ring_drain(&cpu->ring_state, &ops);
unlock:
	mutex_unlock(&cpu->lock);
	return handled;
}
