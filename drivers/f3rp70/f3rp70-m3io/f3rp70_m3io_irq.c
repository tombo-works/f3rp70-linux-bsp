// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/bits.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/msg.h>
#include <linux/sprintf.h>
#include <linux/string.h>

#include "f3rp70_m3io_internal.h"

static void f3rp70_m3io_irq_assert_err_led(struct f3rp70_m3io *io)
{
	if (!io->syshw)
		return;
	f3rp70_syshw_update_leds(io->syshw, BIT(F3RP70_SYSHW_LED_ERR),
				 BIT(F3RP70_SYSHW_LED_ERR));
}

static bool f3rp70_m3io_irq_sram_log(const char *message)
{
	struct f3rp70_sram *sram;
	char buffer[F3RP70_SRAM_LOG_MESSAGE_SIZE] = { 0 };
	int ret;

	if (f3rp70_sram_get_active(&sram))
		return false;
	snprintf(buffer, sizeof(buffer), "%s", message);
	ret = f3rp70_sram_log_add(sram, buffer);
	f3rp70_sram_put(sram);
	return ret == 0;
}

static void f3rp70_m3io_irq_log_bus_error(struct f3rp70_m3io *io,
					  unsigned int unit, unsigned int slot,
					  const char *stage, int err)
{
	char message[F3RP70_SRAM_LOG_MESSAGE_SIZE];

	/* Rate-limit SRAM writes so repeated bus faults never wipe the log ring. */
	if (io->sram_bus_logs >= F3RP70_M3IO_SRAM_LOG_LIMIT)
		return;
	snprintf(message, sizeof(message),
		 "[SYSTEM] m3io irq %s failed u%u s%u err:%d",
		 stage, unit, slot, err);
	if (f3rp70_m3io_irq_sram_log(message))
		io->sram_bus_logs++;
}

void __f3rp70_m3io_irq_mask_line_locked(struct f3rp70_m3io *io)
{
	if (io->irq_enabled) {
		disable_irq_nosync(io->irq);
		io->irq_enabled = false;
	}
}

static int f3rp70_m3io_irq_bus_rw16(struct f3rp70_bus *bus,
				    const struct f3rp70_bus_io_addr *base,
				    u16 *words_buf, unsigned int words,
				    bool is_write)
{
	struct f3rp70_bus_io_addr addr = *base;
	unsigned int offset = 0;
	int ret;

	while (offset < words) {
		unsigned int step = words - offset;

		if (step > F3RP70_BUS_IO_MAX_WORDS)
			step = F3RP70_BUS_IO_MAX_WORDS;
		addr.offset = base->offset + offset * F3RP70_BUS_WORD_BYTES;
		if (is_write)
			ret = f3rp70_bus_io_write(bus, &addr,
						  words_buf + offset, step);
		else
			ret = f3rp70_bus_io_read(bus, &addr,
						 words_buf + offset, step);
		if (ret)
			return ret;
		offset += step;
	}
	return 0;
}

static void f3rp70_m3io_irq_project_slot(struct f3rp70_m3io *io,
					 unsigned int unit, unsigned int slot)
{
	unsigned int idx = f3rp70_bus_module_index(unit, slot);
	struct f3rp70_m3io_slot_state *st = &io->slots[idx];
	struct f3rp70_bus_io_irq_state table = {
		.qid = st->qid,
		.words = st->words,
		.sndcnt = st->sndcnt,
		.errcnt_io = io->counters.errcnt_io,
		.errcnt_pass = io->counters.errcnt_pass,
		.errcnt_bus = io->errcnt_bus,
		.errcode_io = io->counters.errcode_io,
		.errcode_bus = io->errcode_bus,
	};

	memcpy(table.mask, st->mask, sizeof(table.mask));
	f3rp70_bus_io_set_irq_table(io->bus, unit, slot, &table);
}

static bool f3rp70_m3io_irq_any_active(const struct f3rp70_m3io *io)
{
	unsigned int i;

	for (i = 0; i < F3RP70_BUS_MOD_COUNT; i++)
		if (io->slots[i].qid >= 0)
			return true;
	return false;
}

static bool f3rp70_m3io_irq_should_enable(const struct f3rp70_m3io *io)
{
	return f3rp70_m3io_irq_any_active(io) || io->monitor_extr;
}

void __f3rp70_m3io_irq_subunit_work(struct work_struct *work)
{
	struct f3rp70_m3io *io = container_of(work, struct f3rp70_m3io,
					      subunit_work);
	unsigned int mask = (unsigned int)atomic_xchg(&io->pending_subunit_mask, 0);
	unsigned int unit;

	for (unit = 1U; unit < F3RP70_BUS_UNITS; unit++) {
		bool changed = false;
		int ret;

		if (!(mask & BIT(unit)))
			continue;
		ret = f3rp70_bus_subunit_scan(io->bus, unit, &changed);
		if (ret && ret != -ENODEV)
			dev_warn_ratelimited(io->dev,
					     "subunit scan failed u%u: %d\n",
					     unit, ret);
	}
}

static int f3rp70_m3io_irq_compute_mask(enum f3rp70_m3io_reg_action action,
					const struct m3io_notify_irq *req,
					const struct f3rp70_m3io_slot_state *st,
					unsigned int irq_words,
					u16 next_mask[F3RP70_BUS_IRQ_MASK_WORDS],
					u16 newly[F3RP70_BUS_IRQ_MASK_WORDS],
					bool *active_after,
					bool *any_newly,
					int *next_qid)
{
	unsigned int i;

	memcpy(next_mask, st->mask, sizeof(st->mask));
	if (action == F3RP70_M3IO_REG_ENABLE) {
		if (!req->data.channel ||
		    req->data.channel > irq_words * F3RP70_M3IO_WORD_BITS ||
		    req->qid < 0)
			return -F3RP70_M3IO_ERR_BAD_PARAM;
		next_mask[(req->data.channel - 1) / F3RP70_M3IO_WORD_BITS] |=
			(u16)(1U << ((req->data.channel - 1) %
				     F3RP70_M3IO_WORD_BITS));
	} else if (action == F3RP70_M3IO_REG_DISABLE) {
		if (!req->data.channel ||
		    req->data.channel > irq_words * F3RP70_M3IO_WORD_BITS)
			return -F3RP70_M3IO_ERR_BAD_PARAM;
		next_mask[(req->data.channel - 1) / F3RP70_M3IO_WORD_BITS] &=
			(u16)~(1U << ((req->data.channel - 1) %
				      F3RP70_M3IO_WORD_BITS));
	} else {
		for (i = irq_words; i < F3RP70_BUS_IRQ_MASK_WORDS; i++) {
			if (req->data.mask[i])
				return -F3RP70_M3IO_ERR_BAD_PARAM;
			next_mask[i] = 0;
		}
		for (i = 0; i < irq_words; i++)
			next_mask[i] = req->data.mask[i];
	}

	*active_after = false;
	*any_newly = false;
	for (i = 0; i < F3RP70_BUS_IRQ_MASK_WORDS; i++) {
		newly[i] = (u16)(next_mask[i] & ~st->mask[i]);
		if (next_mask[i])
			*active_after = true;
		if (newly[i])
			*any_newly = true;
	}
	if (action == F3RP70_M3IO_REG_MASK && *active_after && req->qid < 0)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	*next_qid = !*active_after ? -1 :
		    action == F3RP70_M3IO_REG_DISABLE ? st->qid : req->qid;
	return 0;
}

int __f3rp70_m3io_irq_configure(struct f3rp70_m3io *io,
				enum f3rp70_m3io_reg_action action,
				const struct m3io_notify_irq *req)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_system sys;
	struct f3rp70_m3io_slot_state *st;
	struct f3rp70_bus_io_addr mask_addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = req->unit,
		.slot = req->slot,
	};
	struct f3rp70_bus_io_addr route_addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = F3RP70_M3IO_BYTE_BYTES,
		.unit = req->unit,
		.slot = req->slot,
		.offset = F3RP70_M3IO_REG_ROUTE,
	};
	u16 next_mask[F3RP70_BUS_IRQ_MASK_WORDS] = { 0 };
	u16 newly[F3RP70_BUS_IRQ_MASK_WORDS] = { 0 };
	u16 clear_status[F3RP70_BUS_IRQ_MASK_WORDS] = { 0 };
	u8 route;
	unsigned int idx, i;
	bool active_after, any_newly;
	int next_qid;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, req->unit, req->slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_irq(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	ret = f3rp70_bus_get_system(io->bus, &sys);
	if (ret)
		return ret;

	idx = f3rp70_bus_module_index(req->unit, req->slot);
	st = &io->slots[idx];
	ret = f3rp70_m3io_irq_compute_mask(action, req, st, caps.irq_words,
					   next_mask, newly, &active_after,
					   &any_newly, &next_qid);
	if (ret)
		return ret;

	ret = __f3rp70_m3io_access_prepare_module(io, req->unit, req->slot,
						  &mod);
	if (ret)
		return ret;

	/*
	 * Clear stale latched status bits before enabling an inactive slot
	 * (write 0x0000 matching legacy 4.14) or when enabling additional
	 * channels on an already-active slot (Write-0-to-Clear newly enabled
	 * bits without dropping pending events on existing channels).
	 */
	if (active_after && (st->qid < 0 || any_newly)) {
		struct f3rp70_bus_io_addr status_addr = {
			.space = F3RP70_BUS_SPACE_MEMORY,
			.bank = F3RP70_BUS_BIC_BANK_TASK,
			.width = F3RP70_BUS_WORD_BYTES,
			.unit = req->unit,
			.slot = req->slot,
			.offset = mod.status_offset,
		};

		for (i = 0; i < caps.irq_words; i++)
			clear_status[i] = (st->qid < 0 || caps.zero_ack) ?
					  0U : (u16)~newly[i];
		ret = f3rp70_m3io_irq_bus_rw16(io->bus, &status_addr,
					       clear_status, caps.irq_words,
					       true);
		if (ret)
			return ret;
	}

	mask_addr.offset = mod.mask_offset;
	ret = f3rp70_m3io_irq_bus_rw16(io->bus, &mask_addr, next_mask,
				       caps.irq_words, true);
	if (ret)
		return ret;

	route = active_after ? f3rp70_m3io_module_route_value(sys.self_slot) : 0;
	ret = f3rp70_bus_io_write(io->bus, &route_addr, &route, 1);
	if (ret) {
		f3rp70_m3io_irq_bus_rw16(io->bus, &mask_addr, st->mask,
					 caps.irq_words, true);
		return ret;
	}

	st->words = caps.irq_words;
	memcpy(st->mask, next_mask, sizeof(st->mask));
	st->qid = next_qid;
	f3rp70_m3io_irq_project_slot(io, req->unit, req->slot);

	if (active_after) {
		if (!io->irq_enabled && !io->removing) {
			io->unexpected_irqs = 0;
			io->stray_lr_irqs = 0;
			io->irq_enabled = true;
			enable_irq(io->irq);
		}
	} else if (!f3rp70_m3io_irq_should_enable(io)) {
		__f3rp70_m3io_irq_mask_line_locked(io);
	}
	return 0;
}

static void f3rp70_m3io_irq_deliver(struct f3rp70_m3io *io, unsigned int unit,
				    unsigned int slot, int qid,
				    unsigned int words, const u16 *status,
				    const u16 *mask)
{
	unsigned int word, bit;
	bool attempted = false;

	for (word = 0; word < words; word++) {
		u16 selected = status[word] & mask[word];

		for (bit = 0; bit < F3RP70_M3IO_WORD_BITS; bit++) {
			struct f3rp70_m3io_irq_message message;
			long error;

			if (!(selected & BIT(bit)))
				continue;
			attempted = true;
			message = (struct f3rp70_m3io_irq_message) {
				.unit = (s32)unit,
				.slot = (s32)slot,
				.channel = (s32)(word * F3RP70_M3IO_WORD_BITS +
						 bit + 1U),
			};
			error = f3rp70_do_msgsnd(qid, F3RP70_M3IO_MSGTYPE,
						 &message, sizeof(message));
			if (error) {
				io->counters.errcnt_io++;
				io->counters.errcode_io = (u32)error;
				f3rp70_m3io_irq_assert_err_led(io);
				dev_warn_ratelimited(io->dev,
						     "I/O notify msgsnd failed: %ld\n",
						     error);
			} else {
				io->counters.sndcnt++;
			}
		}
	}
	if (!attempted)
		io->counters.errcnt_pass++;
}

static void f3rp70_m3io_irq_silence_stray(struct f3rp70_m3io *io,
					  unsigned int unit, unsigned int slot,
					  const struct f3rp70_bus_system *sys)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr route_addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_ROUTE,
	};
	struct f3rp70_bus_io_addr ack_addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_M3IO_BYTE_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_SOURCE_ACK,
	};
	struct f3rp70_bus_io_addr ctrl_addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_CONTROL,
	};
	u16 source_mask = f3rp70_bus_irq_source_mask(sys->self_slot);
	u16 source_val = 0, ctrl_zero = 0;
	u8 zero8 = 0;

	if (__f3rp70_m3io_access_read_mod(io, unit, slot, &mod) ||
	    f3rp70_m3io_module_validate_irq(&mod, &caps))
		return;
	if (f3rp70_bus_io_read(io->bus, &route_addr, &source_val, 1))
		return;
	if ((source_val & source_mask) != source_mask)
		return;

	/* 3-stage hardware IRQ clear: SOURCE_ACK -> clear ROUTE -> CONTROL=0. */
	f3rp70_bus_io_write(io->bus, &ack_addr, &zero8, 1);
	route_addr.width = F3RP70_M3IO_BYTE_BYTES;
	f3rp70_bus_io_write(io->bus, &route_addr, &zero8, 1);
	f3rp70_bus_io_write(io->bus, &ctrl_addr, &ctrl_zero, 1);
}

static bool f3rp70_m3io_irq_handle_slot(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					const struct f3rp70_bus_system *sys)
{
	unsigned int idx = f3rp70_bus_module_index(unit, slot);
	struct f3rp70_m3io_slot_state *st = &io->slots[idx];
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	struct f3rp70_bus_io_addr route_addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_ROUTE,
	};
	struct f3rp70_bus_io_addr ack_addr = {
		.space = F3RP70_BUS_SPACE_REGISTER,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_M3IO_BYTE_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_SOURCE_ACK,
	};
	struct f3rp70_bus_io_addr status_addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
	};
	struct f3rp70_bus_io_addr ctrl_addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_ISR,
		.width = F3RP70_BUS_WORD_BYTES,
		.unit = unit,
		.slot = slot,
		.offset = F3RP70_M3IO_REG_CONTROL,
	};
	u16 status[F3RP70_BUS_IRQ_MASK_WORDS] = { 0 };
	u16 source_val = 0, ctrl_zero = 0;
	u16 ack_words[F3RP70_BUS_IRQ_MASK_WORDS] = { 0 };
	u8 ack_zero = 0;
	u16 source_mask = f3rp70_bus_irq_source_mask(sys->self_slot);
	u32 before_snd = io->counters.sndcnt;
	unsigned int i;
	bool mask_line = false;
	int ret;

	if (__f3rp70_m3io_access_read_mod(io, unit, slot, &mod) ||
	    f3rp70_m3io_module_validate_irq(&mod, &caps))
		return false;

	if (f3rp70_bus_io_read(io->bus, &route_addr, &source_val, 1))
		return false;
	if ((source_val & source_mask) != source_mask)
		return false;

	ret = f3rp70_bus_io_write(io->bus, &ack_addr, &ack_zero, 1);
	if (ret) {
		io->errcnt_bus++;
		f3rp70_m3io_irq_assert_err_led(io);
		dev_warn_ratelimited(io->dev,
				     "I/O source ack failed u%u s%u: %d\n",
				     unit, slot, ret);
		f3rp70_m3io_irq_log_bus_error(io, unit, slot, "source_ack", ret);
	}

	status_addr.offset = mod.status_offset;
	ret = f3rp70_m3io_irq_bus_rw16(io->bus, &status_addr, status,
				       caps.irq_words, false);
	if (ret) {
		io->errcnt_bus++;
		io->errcode_bus |= F3RP70_M3IO_BUS_ERR_STATUS_READ;
		f3rp70_m3io_irq_assert_err_led(io);
		f3rp70_m3io_irq_log_bus_error(io, unit, slot, "status_read",
					      ret);
		/* Attempt to release latch and mask IRQ line to stop storm. */
		f3rp70_bus_io_write(io->bus, &ctrl_addr, &ctrl_zero, 1);
		__f3rp70_m3io_irq_mask_line_locked(io);
		f3rp70_m3io_irq_project_slot(io, unit, slot);
		return true;
	}

	/* Write-0-to-Clear (~status) for DIO/NDIO/SREG, or 0 for LREG (4.14). */
	for (i = 0; i < caps.irq_words; i++)
		ack_words[i] = caps.zero_ack ? 0U : (u16)~status[i];
	ret = f3rp70_m3io_irq_bus_rw16(io->bus, &status_addr, ack_words,
				       caps.irq_words, true);
	if (ret) {
		io->errcnt_bus++;
		io->errcode_bus |= F3RP70_M3IO_BUS_ERR_STATUS_ACK;
		f3rp70_m3io_irq_assert_err_led(io);
		f3rp70_m3io_irq_log_bus_error(io, unit, slot, "status_ack", ret);
		mask_line = true;
	}

	ret = f3rp70_bus_io_write(io->bus, &ctrl_addr, &ctrl_zero, 1);
	if (ret) {
		io->errcnt_bus++;
		io->errcode_bus |= F3RP70_M3IO_BUS_ERR_CTRL_CLEAR;
		f3rp70_m3io_irq_assert_err_led(io);
		f3rp70_m3io_irq_log_bus_error(io, unit, slot, "ctrl_clear", ret);
		mask_line = true;
	}

	if (mask_line)
		__f3rp70_m3io_irq_mask_line_locked(io);

	f3rp70_m3io_irq_deliver(io, unit, slot, st->qid, caps.irq_words,
				status, st->mask);
	st->sndcnt += io->counters.sndcnt - before_snd;
	f3rp70_m3io_irq_project_slot(io, unit, slot);
	return true;
}

irqreturn_t __f3rp70_m3io_irq_thread(int irq, void *context)
{
	struct f3rp70_m3io *io = context;
	struct f3rp70_bus_system sys;
	bool handled = false;
	unsigned int i;

	mutex_lock(&io->lock);
	if (io->removing || !io->irq_enabled) {
		__f3rp70_m3io_irq_mask_line_locked(io);
		goto unlock;
	}
	if (f3rp70_bus_get_system(io->bus, &sys)) {
		__f3rp70_m3io_irq_mask_line_locked(io);
		goto unlock;
	}

	for (i = 0; i < F3RP70_BUS_MOD_COUNT; i++) {
		if (io->slots[i].qid < 0)
			continue;
		if (f3rp70_m3io_irq_handle_slot(io, i / F3RP70_BUS_SLOTS,
						(i % F3RP70_BUS_SLOTS) + 1,
						&sys))
			handled = true;
	}

	if (handled) {
		io->stray_lr_irqs = 0;
	} else if (sys.self_slot == F3RP70_BUS_PRIMARY_CPUNO) {
		unsigned int unit_mask = 0;
		int probe_ret = f3rp70_bus_io_probe_stray_lr(io->bus,
							     &unit_mask);

		if (probe_ret < 0) {
			io->errcnt_bus++;
			f3rp70_m3io_irq_assert_err_led(io);
			f3rp70_m3io_irq_log_bus_error(io, 0, 0, "probe_lr",
						      probe_ret);
			__f3rp70_m3io_irq_mask_line_locked(io);
			goto unlock;
		}
		if (probe_ret > 0) {
			ktime_t now = ktime_get();

			handled = true;
			if (unit_mask) {
				static const char sub_msg[] =
					"[SYSTEM] a subunit system is detected";

				if (io->sram_subunit_logs <
				    F3RP70_M3IO_SRAM_LOG_LIMIT &&
				    f3rp70_m3io_irq_sram_log(sub_msg))
					io->sram_subunit_logs++;
				atomic_or((int)unit_mask,
					  &io->pending_subunit_mask);
				if (!io->removing)
					schedule_work(&io->subunit_work);
			}
			/*
			 * Reset stray-LR counter after a quiet interval so
			 * normal cumulative subunit power-cycles never trip
			 * the RT IRQ storm guard, while rapid bursts still do.
			 */
			if (io->stray_lr_irqs &&
			    ktime_after(now,
					ktime_add_ms(io->stray_lr_last_time,
						     F3RP70_M3IO_STRAY_LR_QUIET_MS)))
				io->stray_lr_irqs = 0;
			io->stray_lr_last_time = now;
			if (++io->stray_lr_irqs >
			    F3RP70_M3IO_UNEXPECTED_IRQ_LIMIT) {
				static const char unexp_msg[] =
					"[SYSTEM] unexpected I/O interrupt is detected";

				__f3rp70_m3io_irq_mask_line_locked(io);
				f3rp70_m3io_irq_assert_err_led(io);
				if (!io->unexpected_logged &&
				    f3rp70_m3io_irq_sram_log(unexp_msg))
					io->unexpected_logged = true;
			}
		}
	}

	if (handled) {
		io->unexpected_irqs = 0;
		/* Legacy 4.14 @01o: LR control transfer dummy read on handled IRQ. */
		if (io->has_extr)
			f3rp70_bus_io_lr_dummy_read(io->bus);
	} else {
		/* Silence any stray unregistered slot source and bound storms. */
		for (i = 0; i < F3RP70_BUS_MOD_COUNT; i++) {
			if (io->slots[i].qid >= 0)
				continue;
			f3rp70_m3io_irq_silence_stray(io, i / F3RP70_BUS_SLOTS,
						      (i % F3RP70_BUS_SLOTS) + 1,
						      &sys);
		}
		if (++io->unexpected_irqs > F3RP70_M3IO_UNEXPECTED_IRQ_LIMIT) {
			__f3rp70_m3io_irq_mask_line_locked(io);
			f3rp70_m3io_irq_assert_err_led(io);
			if (!io->unexpected_logged) {
				const char *msg =
					"[SYSTEM] unexpected I/O interrupt is detected";

				if (f3rp70_m3io_irq_sram_log(msg))
					io->unexpected_logged = true;
			}
		}
	}
unlock:
	mutex_unlock(&io->lock);
	return handled ? IRQ_HANDLED : IRQ_NONE;
}

void __f3rp70_m3io_irq_stop(struct f3rp70_m3io *io)
{
	struct m3io_notify_irq clear_req = { 0 };
	unsigned int i;

	mutex_lock(&io->lock);
	io->removing = true;
	__f3rp70_m3io_irq_mask_line_locked(io);
	for (i = 0; i < F3RP70_BUS_MOD_COUNT; i++) {
		unsigned int unit = i / F3RP70_BUS_SLOTS;
		unsigned int slot = (i % F3RP70_BUS_SLOTS) + 1;
		int ret;

		if (io->slots[i].qid < 0)
			continue;
		clear_req.unit = (u16)unit;
		clear_req.slot = (u16)slot;
		clear_req.qid = -1;
		ret = __f3rp70_m3io_irq_configure(io, F3RP70_M3IO_REG_MASK,
						  &clear_req);
		if (ret) {
			dev_warn(io->dev,
				 "I/O irq stop clear failed u%u s%u: %d\n",
				 unit, slot, ret);
			io->slots[i].qid = -1;
			memset(io->slots[i].mask, 0, sizeof(io->slots[i].mask));
			f3rp70_m3io_irq_project_slot(io, unit, slot);
		}
	}
	__f3rp70_m3io_irq_mask_line_locked(io);
	mutex_unlock(&io->lock);
	synchronize_irq(io->irq);
	cancel_work_sync(&io->subunit_work);
}
