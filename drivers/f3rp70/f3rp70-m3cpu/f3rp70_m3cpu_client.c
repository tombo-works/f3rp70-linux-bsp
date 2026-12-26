// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/build_bug.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/jiffies.h>
#include <linux/limits.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/unaligned.h>
#include <linux/wait.h>

#include "f3rp70_m3cpu_internal.h"

#define F3RP70_M3CPU_CCA_FLAG_CLEAR	0U
#define F3RP70_M3CPU_CCA_FLAG_SET	1U
#define F3RP70_M3CPU_STALE_RES_MAX	2U

static_assert(F3RP70_M3CPU_MCMD_CCA_BYTES == F3RP70_BUS_CPU_CCA_BUF_SIZE);
static_assert(sizeof(struct m3cpu_cmd) == 2082U);

static int f3rp70_m3cpu_client_arm_req(struct f3rp70_bus *bus,
				       unsigned int dest_slot)
{
	return f3rp70_bus_cpu_cca_set_flags(bus, dest_slot,
					    F3RP70_M3CPU_CCA_FLAG_CLEAR,
					    F3RP70_M3CPU_CCA_FLAG_CLEAR,
					    F3RP70_M3CPU_CCA_FLAG_SET);
}

static int f3rp70_m3cpu_client_clear_flags(struct f3rp70_bus *bus,
					   unsigned int dest_slot)
{
	return f3rp70_bus_cpu_cca_set_flags(bus, dest_slot,
					    F3RP70_M3CPU_CCA_FLAG_CLEAR,
					    F3RP70_M3CPU_CCA_FLAG_CLEAR,
					    F3RP70_M3CPU_CCA_FLAG_CLEAR);
}

/*
 * Non-blocking wait_event condition: must NEVER take sleeping locks or touch
 * MMIO because wait_event_killable_timeout() evaluates it with task state set
 * to TASK_KILLABLE. Sequence advances on COD_MEND, ring error, and teardown.
 */
static bool f3rp70_m3cpu_client_cmd_woke(struct f3rp70_m3cpu *cpu,
					 unsigned int slot, int seq)
{
	return atomic_read(&cpu->cmd_seq[slot]) != seq ||
	       READ_ONCE(cpu->removing) ||
	       READ_ONCE(cpu->ring_state.error) != 0;
}

static unsigned long f3rp70_m3cpu_client_cmd_timeout(const u8 timeout[4])
{
	u32 seconds = get_unaligned_le32(timeout);
	unsigned long max_sec = (unsigned long)LONG_MAX / HZ;

	if ((unsigned long)seconds >= max_sec)
		return (unsigned long)LONG_MAX;
	return (unsigned long)seconds * HZ;
}

static int f3rp70_m3cpu_client_submit_locked(struct f3rp70_m3cpu *cpu,
					     unsigned int dest_slot,
					     const u8 *wire, size_t wire_len)
{
	int ret;

	if (cpu->removing)
		return -ENODEV;
	if (cpu->ring_state.error)
		return cpu->ring_state.error == -ENODEV ?
		       -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;

	__f3rp70_m3cpu_event_update_irq_locked(cpu);
	ret = f3rp70_bus_cpu_cca_write_req(cpu->bus, dest_slot, wire, wire_len);
	if (!ret)
		ret = f3rp70_m3cpu_client_arm_req(cpu->bus, dest_slot);
	if (ret)
		f3rp70_m3cpu_client_clear_flags(cpu->bus, dest_slot);
	return ret;
}

static int f3rp70_m3cpu_client_read_res_locked(struct f3rp70_m3cpu *cpu,
					       unsigned int dest_slot,
					       struct m3cpu_cmd *cmd,
					       bool little_endian, u8 *res_buf)
{
	u16 raw_data_size = 0;
	size_t res_len;
	int ret;

	ret = f3rp70_bus_cpu_cca_read_res_size(cpu->bus, dest_slot,
					       &raw_data_size);
	if (!ret) {
		res_len = f3rp70_m3cpu_mcmd_res_wire_len(raw_data_size,
							 little_endian);
		ret = f3rp70_bus_cpu_cca_read_res(cpu->bus, dest_slot,
						  res_buf, res_len);
	}
	if (ret)
		return ret == -ENODEV ? -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;

	return f3rp70_m3cpu_mcmd_decode_res(res_buf, res_len, &cmd->request,
					    little_endian, &cmd->response);
}

int __f3rp70_m3cpu_client_access_cmd(struct f3rp70_m3cpu *cpu,
				     struct m3cpu_cmd *cmd, bool little_endian)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_bus_system sys;
	unsigned int dest_slot, slot, stale_discards = 0;
	unsigned long timeout_jiffies, deadline, remaining;
	size_t req_len = 0;
	u8 *req_wire, *res_wire, res_flag = 0;
	long wait_ret;
	int io_err = 0, seq, ret;

	ret = f3rp70_m3cpu_mcmd_validate_req(&cmd->request, little_endian);
	if (ret)
		return ret;
	dest_slot = cmd->request.dest_slot;
	slot = dest_slot - 1U;

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else if (cpu->irq < 0)
		ret = -F3RP70_M3CPU_ERR_INVALID_FUNC;
	else if (cpu->ring_state.error)
		ret = cpu->ring_state.error == -ENODEV ?
		      -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
	else
		ret = f3rp70_bus_read_modules(cpu->bus, 0, dest_slot, 1, &mod);
	if (!ret)
		ret = f3rp70_bus_get_system(cpu->bus, &sys);
	mutex_unlock(&cpu->lock);
	if (ret)
		return ret;
	if (!mod.type)
		return -F3RP70_M3CPU_ERR_MODULE_NOT_FOUND;
	if ((mod.type & F3RP70_M3CPU_MOD_TYPE_MASK) !=
	    F3RP70_M3CPU_MOD_TYPE_CPU)
		return -F3RP70_M3CPU_ERR_INVALID_MODULE;

	if ((u8)(cmd->request.src_slot - 1U) >= F3RP70_M3CPU_SLOTS)
		cmd->request.src_slot = (u8)sys.cpuno;

	req_wire = kzalloc(F3RP70_M3CPU_MCMD_CCA_BYTES * 2U, GFP_KERNEL);
	if (!req_wire)
		return -ENOMEM;
	res_wire = req_wire + F3RP70_M3CPU_MCMD_CCA_BYTES;

	ret = f3rp70_m3cpu_mcmd_encode_req(&cmd->request, sys.cpuno,
					   little_endian, req_wire, &req_len);
	if (ret) {
		kfree(req_wire);
		return ret;
	}

	timeout_jiffies = f3rp70_m3cpu_client_cmd_timeout(cmd->timeout);
	deadline = jiffies + timeout_jiffies;

	/* Lock order: cmd_lock[slot] -> cpu->lock -> bus->lock. */
	if (mutex_lock_killable(&cpu->cmd_lock[slot])) {
		kfree(req_wire);
		return -ERESTARTSYS;
	}
	mutex_lock(&cpu->lock);
	seq = atomic_read(&cpu->cmd_seq[slot]);
	ret = f3rp70_m3cpu_client_submit_locked(cpu, dest_slot, req_wire,
						req_len);
	mutex_unlock(&cpu->lock);
	if (ret) {
		mutex_unlock(&cpu->cmd_lock[slot]);
		kfree(req_wire);
		return ret == -ENODEV ? -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
	}

	for (;;) {
		if (!timeout_jiffies)
			remaining = 0;
		else if (time_after_eq(jiffies, deadline))
			remaining = 0;
		else
			remaining = deadline - jiffies;

		wait_ret = wait_event_killable_timeout(cpu->cmd_wq[slot],
						       f3rp70_m3cpu_client_cmd_woke(cpu,
										    slot,
										    seq),
						       remaining);

		mutex_lock(&cpu->lock);
		seq = atomic_read(&cpu->cmd_seq[slot]);
		if (cpu->removing) {
			ret = -ENODEV;
			break;
		}
		if (cpu->ring_state.error) {
			ret = cpu->ring_state.error == -ENODEV ?
			      -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
			break;
		}
		if (wait_ret == -ERESTARTSYS) {
			ret = -ERESTARTSYS;
			break;
		}

		res_flag = 0;
		io_err = f3rp70_bus_cpu_cca_read_res_flag(cpu->bus, dest_slot,
							  &res_flag);
		if (io_err) {
			ret = io_err == -ENODEV ? -ENODEV :
						  -F3RP70_M3CPU_ERR_INTERNAL;
			break;
		}
		if (!res_flag) {
			if (!timeout_jiffies || wait_ret == 0 ||
			    time_after_eq(jiffies, deadline)) {
				ret = -F3RP70_M3CPU_ERR_TIMEOUT;
				break;
			}
			/* Spurious or early wakeup before res_flag latched; keep waiting. */
			mutex_unlock(&cpu->lock);
			continue;
		}

		ret = f3rp70_m3cpu_client_read_res_locked(cpu, dest_slot, cmd,
							  little_endian,
							  res_wire);
		if (ret)
			break;

		/*
		 * Guard against a late response left over from an earlier
		 * timed-out or killed transaction on the same CCA slot.
		 */
		if (f3rp70_m3cpu_mcmd_res_matches_req(&cmd->request,
						      &cmd->response)) {
			if (cmd->response.error_code)
				ret = -EIO;
			break;
		}

		dev_warn_ratelimited(cpu->dev,
				     "discarding stale M-command response on slot %u\n",
				     dest_slot);
		if (++stale_discards > F3RP70_M3CPU_STALE_RES_MAX ||
		    !timeout_jiffies || time_after_eq(jiffies, deadline)) {
			memset(&cmd->response, 0, sizeof(cmd->response));
			ret = -F3RP70_M3CPU_ERR_TIMEOUT;
			break;
		}
		seq = atomic_read(&cpu->cmd_seq[slot]);
		ret = f3rp70_m3cpu_client_submit_locked(cpu, dest_slot,
							req_wire, req_len);
		if (ret) {
			ret = ret == -ENODEV ? -ENODEV :
					       -F3RP70_M3CPU_ERR_INTERNAL;
			break;
		}
		mutex_unlock(&cpu->lock);
	}

	/* Always clear CCA flags, including during unbind, so peers never stall. */
	f3rp70_m3cpu_client_clear_flags(cpu->bus, dest_slot);
	mutex_unlock(&cpu->lock);
	mutex_unlock(&cpu->cmd_lock[slot]);

	kfree(req_wire);
	return ret;
}
