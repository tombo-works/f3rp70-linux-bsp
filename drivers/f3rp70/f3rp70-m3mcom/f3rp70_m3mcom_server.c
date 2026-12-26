// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/kthread.h>
#include <linux/ktime.h>
#include <linux/math.h>
#include <linux/minmax.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <linux/wait.h>

#include "f3rp70_m3mcom_internal.h"

#define F3RP70_M3MCOM_HDR_DWORDS \
	(F3RP70_M3MCOM_RES_HDR_BYTES / F3RP70_M3MCOM_LONG_BYTES)

static u16 f3rp70_m3mcom_server_req_id(const u8 *req)
{
	/* Match 4.14 MCMD_HEADER.dwId >> 16 (upper 16 bits of LE u32 at +2). */
	return f3rp70_m3mcom_cmd_get_u16(req + F3RP70_M3MCOM_OFF_COM_ID +
					 F3RP70_M3MCOM_WORD_BYTES);
}

/* Drop stale bus handle and clear /proc table on unbind until reconnect. */
static void f3rp70_m3mcom_server_drop_bus_on_enodev(struct f3rp70_m3mcom *srv,
						    int ret)
{
	if (ret == -ENODEV && srv->bus) {
		f3rp70_bus_put(srv->bus);
		srv->bus = NULL;
		mutex_lock(&srv->lock);
		srv->tbl_num = 0;
		mutex_unlock(&srv->lock);
	}
}

static int f3rp70_m3mcom_server_io_xfer(struct f3rp70_bus *bus, u8 unit,
					u8 slot, u32 offset, unsigned int width,
					unsigned int words, void *rd_buf,
					const void *wr_buf)
{
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = width,
		.unit = unit,
		.slot = slot,
	};
	unsigned int done = 0;
	u8 *rptr = rd_buf;
	const u8 *wptr = wr_buf;
	int ret;

	while (done < words) {
		unsigned int step = min(words - done, F3RP70_BUS_IO_MAX_WORDS);

		addr.offset = offset + done * width;
		if (wptr)
			ret = f3rp70_bus_io_write(bus, &addr,
						  wptr + done * width, step);
		else
			ret = f3rp70_bus_io_read(bus, &addr,
						 rptr + done * width, step);
		if (ret)
			return ret;
		done += step;
	}
	return 0;
}

static void f3rp70_m3mcom_server_fill_self(const struct f3rp70_bus_module_info *mod,
					   unsigned int self_idx,
					   struct f3rp70_m3mcom_poll_entry *entry)
{
	memset(entry, 0, sizeof(*entry));
	entry->unit = (u8)mod->unit;
	entry->slot = (u8)mod->slot;
	entry->is_cpu = true;
	entry->module_info = mod->subtype;
	entry->type = F3RP70_M3MCOM_TARGET_MEM;
	entry->req_size = F3RP70_BUS_CPU_CCA_BUF_SIZE;
	entry->res_size = F3RP70_BUS_CPU_CCA_BUF_SIZE;
	entry->proc_req_flag = mod->address + F3RP70_BUS_CPU_CCA_REQ_FLAGS +
			       self_idx * F3RP70_BUS_CPU_CCA_FLAG_STRIDE;
	entry->proc_res_flag = mod->address + F3RP70_BUS_CPU_CCA_RES_FLAGS +
			       self_idx * F3RP70_BUS_CPU_CCA_FLAG_STRIDE;
	entry->proc_req_area = mod->address + F3RP70_BUS_CPU_CCA_REQ_BUF +
			       self_idx * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	entry->proc_res_area = mod->address + F3RP70_BUS_CPU_CCA_RES_BUF +
			       self_idx * F3RP70_BUS_CPU_CCA_BUF_SIZE;
}

static int f3rp70_m3mcom_server_build_plnk(struct f3rp70_m3mcom *srv,
					   unsigned int unit, unsigned int slot,
					   const struct f3rp70_bus_module_info *mod,
					   unsigned int self_cpu,
					   struct f3rp70_m3mcom_poll_entry *entry)
{
	u16 req_cactl[F3RP70_M3MCOM_CACTL_WORDS];
	u16 res_cactl[F3RP70_M3MCOM_CACTL_WORDS];
	int ret;

	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, (u8)unit, (u8)slot,
					   mod->req_coms,
					   F3RP70_M3MCOM_WORD_BYTES,
					   F3RP70_M3MCOM_CACTL_WORDS,
					   req_cactl, NULL);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return ret;
	}
	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, (u8)unit, (u8)slot,
					   mod->res_coms,
					   F3RP70_M3MCOM_WORD_BYTES,
					   F3RP70_M3MCOM_CACTL_WORDS,
					   res_cactl, NULL);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return ret;
	}
	return f3rp70_m3mcom_cmd_build_io_entry((u8)mod->unit, (u8)mod->slot,
						mod->type, mod->subtype,
						mod->address, mod->req_coms,
						mod->res_coms, self_cpu,
						req_cactl, res_cactl, entry);
}

int __f3rp70_m3mcom_server_build_table(struct f3rp70_m3mcom *srv)
{
	struct f3rp70_m3mcom_poll_entry tbl[F3RP70_M3MCOM_POLL_MAX];
	struct f3rp70_bus_system sys;
	struct f3rp70_bus_module_info mod;
	unsigned int unit, slot, idx, self_idx, count = 0;
	u32 gen;
	int ret;

	if (!srv->bus) {
		ret = f3rp70_bus_get_active(&srv->bus);
		if (ret)
			return ret;
	}

	/* Snapshot generation before scanning so concurrent updates trigger a rescan. */
	gen = f3rp70_bus_iot_generation(srv->bus);

	ret = f3rp70_bus_get_system(srv->bus, &sys);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return ret;
	}
	if (sys.cpuno < 1U || sys.cpuno > F3RP70_M3MCOM_CPU_SLOTS)
		return -EINVAL;

	self_idx = sys.cpuno - 1U;
	memset(tbl, 0, sizeof(tbl));

	for (unit = 0; unit < F3RP70_M3MCOM_UNITS &&
	     count < F3RP70_M3MCOM_POLL_MAX; unit++) {
		for (slot = 1U; slot <= F3RP70_M3MCOM_SLOTS &&
		     count < F3RP70_M3MCOM_POLL_MAX; slot++) {
			struct f3rp70_m3mcom_poll_entry entry;

			ret = f3rp70_bus_read_modules(srv->bus, unit, slot, 1,
						      &mod);
			if (ret) {
				if (ret == -ENODEV) {
					f3rp70_m3mcom_server_drop_bus_on_enodev(srv,
										ret);
					return ret;
				}
				continue;
			}

			idx = unit * F3RP70_M3MCOM_SLOTS + (slot - 1U);
			if (idx == self_idx) {
				f3rp70_m3mcom_server_fill_self(&mod, self_idx,
							       &entry);
			} else if (mod.type & F3RP70_M3MCOM_TYP_PLNK) {
				ret = f3rp70_m3mcom_server_build_plnk(srv, unit,
								      slot, &mod,
								      sys.cpuno,
								      &entry);
				if (ret == -ENODEV)
					return ret;
				if (ret)
					continue;
			} else {
				continue;
			}

			tbl[count++] = entry;
		}
	}

	/* Publish the complete table atomically for /proc/m3mcom readers. */
	mutex_lock(&srv->lock);
	memcpy(srv->poll_tbl, tbl, sizeof(tbl));
	srv->tbl_num = count;
	srv->last_iot_gen = gen;
	mutex_unlock(&srv->lock);
	srv->table_dirty = false;
	return 0;
}

static bool f3rp70_m3mcom_server_handle_mem(struct f3rp70_m3mcom *srv,
					    const struct f3rp70_m3mcom_poll_entry *e)
{
	u8 req_flag = 0;
	u16 rq_size, res_data_size, req_id;
	size_t req_len, body_len, res_len;
	int ret;

	ret = f3rp70_bus_cpu_cca_read_req_flag(srv->bus, e->slot, &req_flag);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return false;
	}
	if (!req_flag)
		return false;

	memset(srv->req_buf, 0, sizeof(srv->req_buf));
	ret = f3rp70_bus_cpu_cca_read_req(srv->bus, e->slot, 0, srv->req_buf,
					  F3RP70_M3MCOM_RES_HDR_BYTES);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		pr_warn_ratelimited("f3rp70-m3mcom: CCA req hdr read failed slot=%u err=%d\n",
				    e->slot, ret);
		return false;
	}

	rq_size = f3rp70_m3mcom_cmd_get_u16(srv->req_buf +
					    F3RP70_M3MCOM_OFF_DATA_SIZE);
	if (rq_size > F3RP70_M3MCOM_REQ_HDR_TAIL &&
	    rq_size <= F3RP70_M3MCOM_REQ_DATA_MAX) {
		req_len = min_t(size_t,
				F3RP70_M3MCOM_REQ_HDR_BYTES + (size_t)rq_size,
				F3RP70_M3MCOM_FRAME_MAX);
		body_len = req_len - F3RP70_M3MCOM_RES_HDR_BYTES;
		/* Read only the body beyond byte 20 to avoid header double-fetch. */
		ret = f3rp70_bus_cpu_cca_read_req(srv->bus, e->slot,
						  F3RP70_M3MCOM_RES_HDR_BYTES,
						  srv->req_buf +
						  F3RP70_M3MCOM_RES_HDR_BYTES,
						  body_len);
		if (ret) {
			f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
			pr_warn_ratelimited("f3rp70-m3mcom: CCA req body read failed slot=%u err=%d\n",
					    e->slot, ret);
			return false;
		}
	}

	f3rp70_m3mcom_cmd_exec(&srv->ops, &srv->cmd_work, srv->req_buf,
			       srv->res_buf, e->res_size);
	if (!srv->bus)
		return false;

	res_data_size = f3rp70_m3mcom_cmd_get_u16(srv->res_buf +
						  F3RP70_M3MCOM_OFF_DATA_SIZE);
	res_len = min_t(size_t,
			F3RP70_M3MCOM_OFF_ERR_CODE + (size_t)res_data_size,
			min_t(size_t, e->res_size, F3RP70_M3MCOM_FRAME_MAX));

	/*
	 * Write response payload before asserting MLNK_RES/MLNK_END so the
	 * local client never observes a partially written response buffer.
	 */
	ret = f3rp70_bus_cpu_cca_write_res(srv->bus, e->slot, srv->res_buf,
					   res_len);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		pr_warn_ratelimited("f3rp70-m3mcom: CCA res write failed slot=%u err=%d\n",
				    e->slot, ret);
		return false;
	}
	ret = f3rp70_bus_cpu_cca_complete_res(srv->bus, e->slot);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		pr_warn_ratelimited("f3rp70-m3mcom: CCA complete failed slot=%u err=%d\n",
				    e->slot, ret);
		return false;
	}

	/*
	 * 4.14 compatibility (f3rp7x_mcom.c): TARGET_MEM (local CPU CCA) always
	 * notifies the local m3cpu waiter unconditionally regardless of
	 * IDOPT_INTR, whereas TARGET_IO checks IDOPT_INTR.
	 */
	req_id = f3rp70_m3mcom_server_req_id(srv->req_buf);
	ret = __f3rp70_m3mcom_ops_send_mcom_event(srv, e->slot, req_id);
	if (ret)
		pr_warn_ratelimited("f3rp70-m3mcom: COD_MEND send failed slot=%u req_id=0x%04x err=%d\n",
				    e->slot, req_id, ret);
	return true;
}

static bool f3rp70_m3mcom_server_io_read_req(struct f3rp70_m3mcom *srv,
					     const struct f3rp70_m3mcom_poll_entry *e,
					     bool *req_overflow)
{
	u16 rq_size;
	unsigned int max_req, req_bytes, body_bytes;
	unsigned int dwords, tail_off, tail_bytes;
	int ret;

	*req_overflow = false;
	memset(srv->req_buf, 0, sizeof(srv->req_buf));
	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
					   e->req_area_off,
					   F3RP70_M3MCOM_LONG_BYTES,
					   F3RP70_M3MCOM_HDR_DWORDS,
					   srv->req_buf, NULL);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		pr_warn_ratelimited("f3rp70-m3mcom: IO req hdr read failed u%u s%u err=%d\n",
				    e->unit, e->slot, ret);
		return false;
	}

	rq_size = f3rp70_m3mcom_cmd_get_u16(srv->req_buf +
					    F3RP70_M3MCOM_OFF_DATA_SIZE);
	if (rq_size <= F3RP70_M3MCOM_REQ_HDR_TAIL ||
	    rq_size > F3RP70_M3MCOM_REQ_DATA_MAX)
		return true;

	max_req = min_t(unsigned int, e->req_size, F3RP70_M3MCOM_FRAME_MAX);
	req_bytes = F3RP70_M3MCOM_REQ_HDR_BYTES + (unsigned int)rq_size;
	/*
	 * Reject frames whose payload exceeds the peer's PC-Link request
	 * window rather than truncating and executing with zero-filled tail.
	 */
	if (req_bytes > max_req) {
		*req_overflow = true;
		return true;
	}

	body_bytes = req_bytes - F3RP70_M3MCOM_RES_HDR_BYTES;
	dwords = body_bytes / F3RP70_M3MCOM_LONG_BYTES;
	tail_bytes = body_bytes % F3RP70_M3MCOM_LONG_BYTES;
	/* Round up to dwords when the full padded dword still fits inside max_req. */
	if (tail_bytes &&
	    F3RP70_M3MCOM_RES_HDR_BYTES +
	    (dwords + 1U) * F3RP70_M3MCOM_LONG_BYTES <= max_req) {
		dwords++;
		tail_bytes = 0;
	}

	if (dwords) {
		ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
						   e->req_area_off +
						   F3RP70_M3MCOM_RES_HDR_BYTES,
						   F3RP70_M3MCOM_LONG_BYTES,
						   dwords,
						   srv->req_buf +
						   F3RP70_M3MCOM_RES_HDR_BYTES,
						   NULL);
		if (ret) {
			f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
			pr_warn_ratelimited("f3rp70-m3mcom: IO req body read failed u%u s%u err=%d\n",
					    e->unit, e->slot, ret);
			return false;
		}
	}

	if (tail_bytes) {
		tail_off = F3RP70_M3MCOM_RES_HDR_BYTES +
			   dwords * F3RP70_M3MCOM_LONG_BYTES;
		if (tail_bytes >= F3RP70_M3MCOM_WORD_BYTES) {
			ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit,
							   e->slot,
							   e->req_area_off +
							   tail_off,
							   F3RP70_M3MCOM_WORD_BYTES,
							   1U,
							   srv->req_buf +
							   tail_off, NULL);
			if (ret) {
				f3rp70_m3mcom_server_drop_bus_on_enodev(srv,
									ret);
				pr_warn_ratelimited("f3rp70-m3mcom: IO req tail read failed u%u s%u err=%d\n",
						    e->unit, e->slot, ret);
				return false;
			}
			tail_off += F3RP70_M3MCOM_WORD_BYTES;
			tail_bytes -= F3RP70_M3MCOM_WORD_BYTES;
		}
		if (tail_bytes) {
			ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit,
							   e->slot,
							   e->req_area_off +
							   tail_off, 1U,
							   tail_bytes,
							   srv->req_buf +
							   tail_off, NULL);
			if (ret) {
				f3rp70_m3mcom_server_drop_bus_on_enodev(srv,
									ret);
				pr_warn_ratelimited("f3rp70-m3mcom: IO req byte read failed u%u s%u err=%d\n",
						    e->unit, e->slot, ret);
				return false;
			}
		}
	}
	return true;
}

static bool f3rp70_m3mcom_server_io_write_res(struct f3rp70_m3mcom *srv,
					      const struct f3rp70_m3mcom_poll_entry *e)
{
	u16 flag, res_data_size;
	unsigned int max_res, dwords, tail_off, tail_bytes;
	size_t res_bytes, xfer_bytes;
	int ret;

	max_res = min_t(unsigned int, e->res_size, F3RP70_M3MCOM_FRAME_MAX);
	res_data_size = f3rp70_m3mcom_cmd_get_u16(srv->res_buf +
						  F3RP70_M3MCOM_OFF_DATA_SIZE);
	res_bytes = min_t(size_t,
			  F3RP70_M3MCOM_OFF_ERR_CODE + (size_t)res_data_size,
			  max_res);
	dwords = (unsigned int)(res_bytes / F3RP70_M3MCOM_LONG_BYTES);
	tail_bytes = (unsigned int)(res_bytes % F3RP70_M3MCOM_LONG_BYTES);
	/* Round up to dwords with zero-padded tail when the dword fits in max_res. */
	if (tail_bytes &&
	    (dwords + 1U) * F3RP70_M3MCOM_LONG_BYTES <= max_res) {
		dwords++;
		xfer_bytes = (size_t)dwords * F3RP70_M3MCOM_LONG_BYTES;
		memset(srv->res_buf + res_bytes, 0, xfer_bytes - res_bytes);
		tail_bytes = 0;
	}

	/*
	 * Legacy PC-Link completion order: response payload -> MLNK_RES (0x0100)
	 * -> MLNK_END (0x0001) -> optional COD_MEND IRQ to peer CPU slot.
	 */
	if (dwords) {
		ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
						   e->res_area_off,
						   F3RP70_M3MCOM_LONG_BYTES,
						   dwords, NULL, srv->res_buf);
		if (ret) {
			f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
			pr_warn_ratelimited("f3rp70-m3mcom: IO res write failed u%u s%u err=%d\n",
					    e->unit, e->slot, ret);
			return false;
		}
	}

	if (tail_bytes) {
		tail_off = dwords * F3RP70_M3MCOM_LONG_BYTES;
		if (tail_bytes >= F3RP70_M3MCOM_WORD_BYTES) {
			ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit,
							   e->slot,
							   e->res_area_off +
							   tail_off,
							   F3RP70_M3MCOM_WORD_BYTES,
							   1U, NULL,
							   srv->res_buf +
							   tail_off);
			if (ret) {
				f3rp70_m3mcom_server_drop_bus_on_enodev(srv,
									ret);
				pr_warn_ratelimited("f3rp70-m3mcom: IO res tail write failed u%u s%u err=%d\n",
						    e->unit, e->slot, ret);
				return false;
			}
			tail_off += F3RP70_M3MCOM_WORD_BYTES;
			tail_bytes -= F3RP70_M3MCOM_WORD_BYTES;
		}
		if (tail_bytes) {
			ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit,
							   e->slot,
							   e->res_area_off +
							   tail_off, 1U,
							   tail_bytes, NULL,
							   srv->res_buf +
							   tail_off);
			if (ret) {
				f3rp70_m3mcom_server_drop_bus_on_enodev(srv,
									ret);
				pr_warn_ratelimited("f3rp70-m3mcom: IO res byte write failed u%u s%u err=%d\n",
						    e->unit, e->slot, ret);
				return false;
			}
		}
	}

	flag = F3RP70_M3MCOM_MLNK_RES;
	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
					   e->res_flag_off,
					   F3RP70_M3MCOM_WORD_BYTES, 1U,
					   NULL, &flag);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return false;
	}
	flag = F3RP70_M3MCOM_MLNK_END;
	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
					   e->req_flag_off,
					   F3RP70_M3MCOM_WORD_BYTES, 1U,
					   NULL, &flag);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return false;
	}
	return true;
}

static bool f3rp70_m3mcom_server_handle_io(struct f3rp70_m3mcom *srv,
					   const struct f3rp70_m3mcom_poll_entry *e)
{
	u16 flag = 0, req_id;
	bool req_overflow = false;
	int ret;

	ret = f3rp70_m3mcom_server_io_xfer(srv->bus, e->unit, e->slot,
					   e->req_flag_off,
					   F3RP70_M3MCOM_WORD_BYTES, 1U, &flag,
					   NULL);
	if (ret) {
		f3rp70_m3mcom_server_drop_bus_on_enodev(srv, ret);
		return false;
	}
	if (!(flag & F3RP70_M3MCOM_MLNK_REQ_MASK))
		return false;

	if (!f3rp70_m3mcom_server_io_read_req(srv, e, &req_overflow))
		return false;

	if (req_overflow)
		f3rp70_m3mcom_cmd_build_error_res(srv->req_buf, srv->res_buf,
						  F3RP70_M3MCOM_MCMD_ERR_BUFSIZE_MAX);
	else
		f3rp70_m3mcom_cmd_exec(&srv->ops, &srv->cmd_work, srv->req_buf,
				       srv->res_buf, e->res_size);
	if (!srv->bus)
		return false;

	if (!f3rp70_m3mcom_server_io_write_res(srv, e))
		return false;

	if (e->is_cpu &&
	    (srv->res_buf[F3RP70_M3MCOM_OFF_RES_OPT] &
	     F3RP70_M3MCOM_IDOPT_INTR)) {
		req_id = f3rp70_m3mcom_server_req_id(srv->req_buf);
		ret = __f3rp70_m3mcom_ops_send_mcom_event(srv, e->slot, req_id);
		if (ret)
			pr_warn_ratelimited("f3rp70-m3mcom: COD_MEND send failed slot=%u req_id=0x%04x err=%d\n",
					    e->slot, req_id, ret);
	}
	return true;
}

static bool f3rp70_m3mcom_server_poll_once(struct f3rp70_m3mcom *srv)
{
	unsigned int tbl_num, idx, start;
	bool handled = false;

	if (!srv->bus || srv->table_dirty ||
	    f3rp70_bus_iot_generation(srv->bus) != srv->last_iot_gen) {
		if (__f3rp70_m3mcom_server_build_table(srv))
			return false;
	}

	tbl_num = srv->tbl_num;
	if (!tbl_num)
		return false;

	start = srv->poll_idx % tbl_num;
	idx = start;
	do {
		const struct f3rp70_m3mcom_poll_entry *e;

		idx = (idx + 1U) % tbl_num;
		e = &srv->poll_tbl[idx];
		if (e->type == F3RP70_M3MCOM_TARGET_MEM)
			handled = f3rp70_m3mcom_server_handle_mem(srv, e);
		else if (e->type == F3RP70_M3MCOM_TARGET_IO)
			handled = f3rp70_m3mcom_server_handle_io(srv, e);
		if (handled || !srv->bus)
			break;
	} while (idx != start);

	srv->poll_idx = idx;
	return handled;
}

int __f3rp70_m3mcom_server_thread(void *data)
{
	struct f3rp70_m3mcom *srv = data;

	while (!kthread_should_stop()) {
		bool started, ms_mode;
		int ticks;

		/* TASK_IDLE avoids inflating loadavg and wakes on kthread_stop(). */
		wait_event_idle(srv->start_wq,
				READ_ONCE(srv->started) ||
				kthread_should_stop());
		if (kthread_should_stop())
			break;

		mutex_lock(&srv->lock);
		started = srv->started;
		ms_mode = srv->ms_mode;
		ticks = srv->ticks;
		mutex_unlock(&srv->lock);
		if (!started)
			continue;

		f3rp70_m3mcom_server_poll_once(srv);

		ticks = __f3rp70_m3mcom_driver_clamp_period(ticks, ms_mode);
		if (ms_mode)
			wait_event_interruptible_hrtimeout(srv->start_wq,
							   kthread_should_stop(),
							   ms_to_ktime(ticks));
		else
			wait_event_idle_timeout(srv->start_wq,
						kthread_should_stop(),
						(unsigned long)ticks);
	}
	return 0;
}
