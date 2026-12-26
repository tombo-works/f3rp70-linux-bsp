// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/minmax.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "f3rp70_m3flnet_internal.h"

static int f3rp70_m3flnet_io_ensure_bus(struct f3rp70_m3flnet *flnet)
{
	if (flnet->bus)
		return 0;
	return f3rp70_bus_get_active(&flnet->bus);
}

static bool f3rp70_m3flnet_io_retry_bus(struct f3rp70_m3flnet *flnet, int ret)
{
	if (ret != -ENODEV)
		return false;
	if (flnet->bus) {
		f3rp70_bus_put(flnet->bus);
		flnet->bus = NULL;
	}
	return f3rp70_bus_get_active(&flnet->bus) == 0;
}

int __f3rp70_m3flnet_io_flc_read(struct f3rp70_m3flnet *flnet,
				 unsigned int offset, u16 *dst,
				 unsigned int words)
{
	unsigned int attempt;
	int ret;

	if (!flnet || !dst)
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if ((offset & 1U) || offset > F3RP70_M3FLNET_FLC_SIZE ||
	    words > (F3RP70_M3FLNET_FLC_SIZE - offset) / sizeof(u16))
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet))
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		ret = f3rp70_bus_dma_flc_read(flnet->bus, offset, dst, words);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			return ret ? -F3RP70_M3FLNET_ERR_INTERNAL_ERROR : 0;
	}
	return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
}

int __f3rp70_m3flnet_io_flc_write(struct f3rp70_m3flnet *flnet,
				  unsigned int offset, const u16 *src,
				  unsigned int words)
{
	unsigned int attempt;
	int ret;

	if (!flnet || !src)
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if ((offset & 1U) || offset > F3RP70_M3FLNET_FLC_SIZE ||
	    words > (F3RP70_M3FLNET_FLC_SIZE - offset) / sizeof(u16))
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet))
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		ret = f3rp70_bus_dma_flc_write(flnet->bus, offset, src, words);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			return ret ? -F3RP70_M3FLNET_ERR_INTERNAL_ERROR : 0;
	}
	return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
}

int __f3rp70_m3flnet_io_flc_zero(struct f3rp70_m3flnet *flnet)
{
	unsigned int attempt;
	int ret;

	if (!flnet)
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet))
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		ret = f3rp70_bus_dma_flc_zero(flnet->bus);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			return ret ? -F3RP70_M3FLNET_ERR_INTERNAL_ERROR : 0;
	}
	return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
}

static int f3rp70_m3flnet_io_ensure_m3dev(struct f3rp70_m3flnet *flnet)
{
	if (flnet->m3dev)
		return 0;
	return f3rp70_m3dev_get_active(&flnet->m3dev);
}

static bool f3rp70_m3flnet_io_retry_m3dev(struct f3rp70_m3flnet *flnet, int ret)
{
	if (ret != -ENODEV)
		return false;
	if (flnet->m3dev) {
		f3rp70_m3dev_put(flnet->m3dev);
		flnet->m3dev = NULL;
	}
	return f3rp70_m3dev_get_active(&flnet->m3dev) == 0;
}

int __f3rp70_m3flnet_io_m3dev_get_link_config_locked(struct f3rp70_m3flnet *flnet,
						     u16 relay_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
						     u16 reg_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT])
{
	unsigned int attempt;
	int ret;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_m3dev(flnet))
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		ret = f3rp70_m3dev_get_link_config(flnet->m3dev, relay_cnt,
						   reg_cnt);
		if (!f3rp70_m3flnet_io_retry_m3dev(flnet, ret))
			return ret == -ENODEV ?
			       -F3RP70_M3FLNET_ERR_INTERNAL_ERROR : ret;
	}
	return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
}

/*
 * 4.14 compatibility: NODE_READ/WRITE_COM1/2 pass through m3dev's custom
 * negative errno (-392/-393) unchanged while translating stale -ENODEV to
 * -F3RP70_M3FLNET_ERR_INTERNAL_ERROR.
 */
int __f3rp70_m3flnet_io_m3dev_rw_link_locked(struct f3rp70_m3flnet *flnet,
					     bool is_reg, bool is_write,
					     s32 no, s32 num, u16 *buf)
{
	unsigned int attempt;
	int ret;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_m3dev(flnet))
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		if (is_reg && is_write)
			ret = f3rp70_m3dev_write_link_reg(flnet->m3dev, no,
							  num, buf);
		else if (is_reg)
			ret = f3rp70_m3dev_read_link_reg(flnet->m3dev, no,
							 num, buf);
		else if (is_write)
			ret = f3rp70_m3dev_write_link_relay(flnet->m3dev, no,
							    num, buf);
		else
			ret = f3rp70_m3dev_read_link_relay(flnet->m3dev, no,
							   num, buf);
		if (!f3rp70_m3flnet_io_retry_m3dev(flnet, ret))
			return ret == -ENODEV ?
			       -F3RP70_M3FLNET_ERR_INTERNAL_ERROR : ret;
	}
	return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
}

int __f3rp70_m3flnet_io_find_sys_locked(const struct f3rp70_m3flnet *flnet,
					s32 sys_no)
{
	u8 sys_nos[F3RP70_M3FLNET_MAX_MODULES];
	unsigned int i;

	for (i = 0; i < F3RP70_M3FLNET_MAX_MODULES; i++)
		sys_nos[i] = flnet->mods[i].sys_no;

	return f3rp70_m3flnet_table_find_sys(sys_nos, flnet->modnum, sys_no);
}

static int f3rp70_m3flnet_io_bus_io(struct f3rp70_m3flnet *flnet,
				    const struct f3rp70_bus_io_addr *addr,
				    void *rd_buf, const void *wr_buf,
				    unsigned int words)
{
	unsigned int attempt;
	int ret;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet))
			return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
		if (wr_buf)
			ret = f3rp70_bus_io_write(flnet->bus, addr, wr_buf,
						  words);
		else
			ret = f3rp70_bus_io_read(flnet->bus, addr, rd_buf,
						 words);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			return ret ? -F3RP70_M3FLNET_ERR_IOBUS_ERROR : 0;
	}
	return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
}

static int f3rp70_m3flnet_io_bus_dma_flc(struct f3rp70_m3flnet *flnet,
					 unsigned int flc_offset, u32 io_addr,
					 unsigned int words, bool is_read)
{
	unsigned int attempt;
	int ret;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet))
			return -F3RP70_M3FLNET_ERR_DMA_ERROR;
		ret = f3rp70_bus_dma_flc_burst(flnet->bus, flc_offset, io_addr,
					       words, is_read,
					       F3RP70_M3FLNET_DMA_TIMEOUT_MS);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			return ret ? -F3RP70_M3FLNET_ERR_DMA_ERROR : 0;
	}
	return -F3RP70_M3FLNET_ERR_DMA_ERROR;
}

static int f3rp70_m3flnet_io_mem16_xfer(struct f3rp70_m3flnet *flnet, u8 unit,
					u8 slot, u32 offset, u16 *rd_buf,
					const u16 *wr_buf, unsigned int words)
{
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = sizeof(u16),
		.unit = unit,
		.slot = slot,
	};
	unsigned int done = 0;
	int ret;

	while (done < words) {
		unsigned int step = min(words - done, F3RP70_BUS_IO_MAX_WORDS);

		addr.offset = offset + done * sizeof(u16);
		ret = f3rp70_m3flnet_io_bus_io(flnet, &addr,
					       rd_buf ? rd_buf + done : NULL,
					       wr_buf ? wr_buf + done : NULL,
					       step);
		if (ret)
			return ret;
		done += step;
	}
	return 0;
}

static int f3rp70_m3flnet_io_read16(struct f3rp70_m3flnet *flnet,
				    const struct f3rp70_m3flnet_mod_state *mod,
				    u32 offset, u16 *dst, unsigned int words)
{
	return f3rp70_m3flnet_io_mem16_xfer(flnet, mod->unit, mod->slot,
					    offset, dst, NULL, words);
}

static int f3rp70_m3flnet_io_write16(struct f3rp70_m3flnet *flnet,
				     const struct f3rp70_m3flnet_mod_state *mod,
				     u32 offset, const u16 *src,
				     unsigned int words)
{
	return f3rp70_m3flnet_io_mem16_xfer(flnet, mod->unit, mod->slot,
					    offset, NULL, src, words);
}

int __f3rp70_m3flnet_io_check_link_locked(struct f3rp70_m3flnet *flnet,
					  const struct f3rp70_m3flnet_mod_state *mod)
{
	struct f3rp70_bus_io_addr addr = {
		.space = F3RP70_BUS_SPACE_MEMORY,
		.bank = F3RP70_BUS_BIC_BANK_TASK,
		.width = sizeof(u32),
		.unit = mod->unit,
		.slot = mod->slot,
		.offset = mod->xoff,
	};
	u32 xrel = 0;
	int ret;

	if (!mod->io_base || mod->slot < F3RP70_M3FLNET_MIN_SLOT ||
	    mod->slot > F3RP70_BUS_SLOTS)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	ret = f3rp70_m3flnet_io_bus_io(flnet, &addr, &xrel, NULL, 1);
	if (ret)
		return ret;

	return (xrel & F3RP70_M3FLNET_XREL_NOLINK_BIT) ?
	       -F3RP70_M3FLNET_ERR_NOLINK : 0;
}

static int f3rp70_m3flnet_io_probe_module(struct f3rp70_m3flnet *flnet,
					  u8 sys_no,
					  const struct f3rp70_bus_module_info *bi,
					  struct f3rp70_m3flnet_mod_state *mod)
{
	u16 lx02_raw[F3RP70_M3FLNET_LX02_WORDS];
	u16 relay_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT] = { 0 };
	u16 reg_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT] = { 0 };
	struct f3rp70_m3flnet_lx02_layout layout;
	u16 bank = 0, efa_inf = 0;
	u32 lx02_off;
	u32 win_bytes;
	int ret;

	memset(mod, 0, sizeof(*mod));
	if (!bi->address || bi->end < bi->address)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
	win_bytes = bi->end - bi->address + 1U;

	mod->unit = (u8)bi->unit;
	mod->slot = (u8)bi->slot;
	mod->sys_no = sys_no;
	mod->io_base = bi->address;
	mod->io_size = win_bytes;
	mod->xoff = bi->input_offset;

	ret = f3rp70_m3flnet_io_read16(flnet, mod,
				       F3RP70_M3FLNET_F3LREG_BANK_OFF,
				       &bank, 1);
	if (ret)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	ret = f3rp70_m3flnet_io_read16(flnet, mod,
				       F3RP70_M3FLNET_F3LREG_EFA_INF_OFF,
				       &efa_inf, 1);
	if (ret)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	if (efa_inf < bank)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
	lx02_off = (u32)(efa_inf - bank);
	if (lx02_off > win_bytes ||
	    win_bytes - lx02_off < F3RP70_M3FLNET_LX02_BYTES)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	ret = f3rp70_m3flnet_io_read16(flnet, mod, lx02_off, lx02_raw,
				       F3RP70_M3FLNET_LX02_WORDS);
	if (ret)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	ret = f3rp70_m3flnet_table_parse_lx02(lx02_raw, win_bytes, &layout);
	if (ret)
		return ret;

	mod->myndno = layout.myndno;
	mod->cpusts_off = layout.cpusts_off;
	mod->bufcnt_off = layout.bufcnt_off;
	mod->lwin_off = layout.lwin_off;
	mod->lwinsiz = layout.lwinsiz;
	mod->wwin_off = layout.wwin_off;
	mod->wwinsiz = layout.wwinsiz;

	if (__f3rp70_m3flnet_io_m3dev_get_link_config_locked(flnet, relay_cnt,
							     reg_cnt) == 0) {
		mod->ldevsiz = relay_cnt[sys_no - 1U] /
			       F3RP70_M3FLNET_BITS_PER_WORD;
		mod->wdevsiz = reg_cnt[sys_no - 1U];
	}

	ret = f3rp70_m3flnet_io_read16(flnet, mod,
				       (u32)mod->bufcnt_off +
				       F3RP70_M3FLNET_BUFCNT_MYINF_OFF,
				       (u16 *)&mod->myinf,
				       sizeof(mod->myinf) / sizeof(u16));
	if (ret)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	return 0;
}

static int f3rp70_m3flnet_io_write_mod_mysts_locked(struct f3rp70_m3flnet *flnet,
						    const struct f3rp70_m3flnet_mod_state *mod,
						    const struct f3rp70_m3flnet_mysts *src)
{
	struct f3rp70_m3flnet_mysts encoded;

	encoded.almerr = src->almerr;
	encoded.runstp = src->runstp;
	encoded.errcode = f3rp70_m3flnet_table_encode_com_errcode(src->errcode);
	encoded.ref = src->ref;

	return f3rp70_m3flnet_io_write16(flnet, mod,
					 (u32)mod->cpusts_off +
					 F3RP70_M3FLNET_CPUSTS_MYSTS_OFF,
					 (const u16 *)&encoded,
					 sizeof(encoded) / sizeof(u16));
}

int __f3rp70_m3flnet_io_write_com_status_locked(struct f3rp70_m3flnet *flnet,
						unsigned int table_no,
						const struct f3rp70_m3flnet_mysts *src)
{
	if (table_no >= flnet->modnum || !src)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	return f3rp70_m3flnet_io_write_mod_mysts_locked(flnet,
							&flnet->mods[table_no],
							src);
}

int __f3rp70_m3flnet_io_write_cpu_status_locked(struct f3rp70_m3flnet *flnet)
{
	unsigned int i;
	int ret;

	for (i = 0; i < flnet->modnum; i++) {
		if (!flnet->mods[i].io_base)
			continue;
		ret = __f3rp70_m3flnet_io_write_com_status_locked(flnet, i,
								  &flnet->cpusts);
		if (ret)
			return ret;
	}
	return 0;
}

int __f3rp70_m3flnet_io_set_sys_no_locked(struct f3rp70_m3flnet *flnet,
					  s32 flag,
					  const u16 sys_no_pos[F3RP70_M3FLNET_SYS_SLOTS])
{
	struct f3rp70_bus_module_info *bus_mods;
	struct f3rp70_m3flnet_mod_state new_mods[F3RP70_M3FLNET_MAX_MODULES];
	struct f3rp70_m3flnet_sys_plan plan;
	bool present[F3RP70_M3FLNET_SLOT_ARRAY_LEN] = { false };
	unsigned int attempt, i;
	int ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;

	bus_mods = kmalloc_array(F3RP70_BUS_SLOTS, sizeof(*bus_mods),
				 GFP_KERNEL);
	if (!bus_mods)
		return -ENOMEM;

	for (attempt = 0; attempt < F3RP70_M3FLNET_HANDLE_RETRIES; attempt++) {
		if (f3rp70_m3flnet_io_ensure_bus(flnet)) {
			ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
			goto out_free;
		}
		ret = f3rp70_bus_read_modules(flnet->bus,
					      F3RP70_M3FLNET_MAIN_UNIT,
					      F3RP70_M3FLNET_MIN_SLOT,
					      F3RP70_BUS_SLOTS, bus_mods);
		if (!f3rp70_m3flnet_io_retry_bus(flnet, ret))
			break;
	}
	if (ret) {
		ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
		goto out_free;
	}

	for (i = 0; i < F3RP70_BUS_SLOTS; i++) {
		if (f3rp70_m3flnet_table_is_flnet_module(bus_mods[i].cardid,
							 bus_mods[i].type))
			present[i + 1U] = true;
	}

	ret = f3rp70_m3flnet_table_plan_sys_no(flag, sys_no_pos, present,
					       &plan);
	if (ret)
		goto out_free;

	/* Probe and validate all modules before writing any hardware register. */
	memset(new_mods, 0, sizeof(new_mods));
	for (i = 0; i < plan.modnum; i++) {
		u8 slot = plan.slots[i];

		ret = f3rp70_m3flnet_io_probe_module(flnet, plan.sys_nos[i],
						     &bus_mods[slot - 1U],
						     &new_mods[i]);
		if (ret) {
			ret = -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
			goto out_free;
		}
	}

	/*
	 * Write a clean zeroed refnode bitmap to each candidate module at
	 * cpusts_off + 8 (fixing legacy 4.14 m3InitFlnTable's refnode[tableNo]
	 * offset bug and preventing stale refnode leakage across re-assigned
	 * system slots).
	 */
	{
		const u16 zero_refnode[F3RP70_M3FLNET_NODE_WORDS] = { 0 };

		for (i = 0; i < plan.modnum; i++) {
			ret = f3rp70_m3flnet_io_write16(flnet, &new_mods[i],
							(u32)new_mods[i].cpusts_off +
							F3RP70_M3FLNET_CPUSTS_REFNODE_OFF,
							zero_refnode,
							F3RP70_M3FLNET_NODE_WORDS);
			if (ret) {
				ret = -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
				goto out_free;
			}
		}
	}

	/*
	 * Push initial CPU status to all candidate modules BEFORE committing
	 * flnet->mods/modnum so a hardware write failure never leaves partial
	 * driver state behind. Note: HW register writes across a 2-module pair
	 * are non-transactional if module 1 fails after module 0 succeeds.
	 */
	{
		const struct f3rp70_m3flnet_mysts init_cpusts = {
			.almerr = F3RP70_M3FLNET_ALMERR_NORMAL,
			.runstp = F3RP70_M3FLNET_RUNSTP_RUN,
			.errcode = F3RP70_M3FLNET_ERRCODE_NONE,
			.ref = F3RP70_M3FLNET_REF_ENABLE,
		};

		for (i = 0; i < plan.modnum; i++) {
			ret = f3rp70_m3flnet_io_write_mod_mysts_locked(flnet,
								       &new_mods[i],
								       &init_cpusts);
			if (ret) {
				ret = -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
				goto out_free;
			}
		}

		/* Clear stale FLC DPRAM / status mirrors and commit atomically. */
		ret = __f3rp70_m3flnet_io_flc_zero(flnet);
		if (ret) {
			ret = -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;
			goto out_free;
		}

		mutex_lock(&flnet->status_lock);
		flnet->cpusts = init_cpusts;
		memcpy(flnet->sys_no_inf, plan.sys_no_inf,
		       sizeof(flnet->sys_no_inf));
		memcpy(flnet->mods, new_mods, sizeof(flnet->mods));
		memset(flnet->refnode, 0, sizeof(flnet->refnode));
		memset(flnet->link_sts, 0, sizeof(flnet->link_sts));
		memset(flnet->stninf, 0, sizeof(flnet->stninf));
		flnet->modnum = plan.modnum;
		flnet->active_table = 0;
		mutex_unlock(&flnet->status_lock);
	}

out_free:
	kfree(bus_mods);
	return ret;
}

int __f3rp70_m3flnet_io_write_refnode_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     const u16 words[F3RP70_M3FLNET_NODE_WORDS])
{
	const struct f3rp70_m3flnet_mod_state *mod;
	int ret;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	mod = &flnet->mods[table_no];
	ret = f3rp70_m3flnet_io_write16(flnet, mod,
					(u32)mod->cpusts_off +
					F3RP70_M3FLNET_CPUSTS_REFNODE_OFF,
					words, F3RP70_M3FLNET_NODE_WORDS);
	if (ret)
		return ret;

	mutex_lock(&flnet->status_lock);
	memcpy(flnet->refnode[table_no], words,
	       sizeof(flnet->refnode[table_no]));
	mutex_unlock(&flnet->status_lock);
	return 0;
}

int __f3rp70_m3flnet_io_read_next_node_locked(struct f3rp70_m3flnet *flnet,
					      const struct f3rp70_m3flnet_mod_state *mod,
					      u16 *next_node)
{
	return f3rp70_m3flnet_io_read16(flnet, mod,
					(u32)mod->bufcnt_off +
					F3RP70_M3FLNET_BUFCNT_NEXT_NODE_OFF,
					next_node, 1);
}

int __f3rp70_m3flnet_io_sprdend_on_locked(struct f3rp70_m3flnet *flnet,
					  const struct f3rp70_m3flnet_mod_state *mod)
{
	u16 flag = F3RP70_M3FLNET_STROBE_ON;

	return f3rp70_m3flnet_io_write16(flnet, mod,
					 (u32)mod->bufcnt_off +
					 F3RP70_M3FLNET_BUFCNT_SPRDEND_OFF,
					 &flag, 1);
}

int __f3rp70_m3flnet_io_read_stninf_locked(struct f3rp70_m3flnet *flnet,
					   unsigned int table_no, u16 node,
					   struct f3rp70_m3flnet_stninf *out)
{
	const struct f3rp70_m3flnet_mod_state *mod;
	unsigned int flc_off;
	u32 io_addr;
	int ret;

	if (table_no >= flnet->modnum || node < F3RP70_M3FLNET_MIN_NODE ||
	    node > F3RP70_M3FLNET_MAX_NODES)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	mod = &flnet->mods[table_no];
	flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
						  F3RP70_M3FLNET_FLBUF_STNINF_OFF +
						  (unsigned int)(node - 1U) *
						  F3RP70_M3FLNET_STNINF_SIZE);
	io_addr = mod->io_base + (u32)mod->bufcnt_off +
		  F3RP70_M3FLNET_BUFCNT_STNINF_OFF;

	ret = f3rp70_m3flnet_io_bus_dma_flc(flnet, flc_off, io_addr,
					    F3RP70_M3FLNET_STNINF_WORDS, true);
	if (ret)
		return ret;

	if (out) {
		ret = __f3rp70_m3flnet_io_flc_read(flnet, flc_off, (u16 *)out,
						   F3RP70_M3FLNET_STNINF_WORDS);
		if (ret)
			return ret;
	}
	return 0;
}

void __f3rp70_m3flnet_io_cache_stninf_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no, u16 node,
					     const struct f3rp70_m3flnet_stninf *stn)
{
	if (table_no >= F3RP70_M3FLNET_MAX_MODULES ||
	    node < F3RP70_M3FLNET_MIN_NODE ||
	    node > F3RP70_M3FLNET_MAX_NODES)
		return;

	mutex_lock(&flnet->status_lock);
	if (stn)
		flnet->stninf[table_no][node - 1U] = *stn;
	else
		memset(&flnet->stninf[table_no][node - 1U], 0,
		       sizeof(flnet->stninf[table_no][node - 1U]));
	mutex_unlock(&flnet->status_lock);
}

int __f3rp70_m3flnet_io_read_sts_locked(struct f3rp70_m3flnet *flnet,
					unsigned int table_no,
					struct f3rp70_m3flnet_flmbuf *out)
{
	const struct f3rp70_m3flnet_mod_state *mod;
	struct f3rp70_m3flnet_flmbuf snap;
	u16 stn_discard[F3RP70_M3FLNET_STNINF_WORDS];
	unsigned int flc_off;
	int ret;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	mod = &flnet->mods[table_no];
	ret = f3rp70_m3flnet_io_read16(flnet, mod,
				       (u32)mod->bufcnt_off +
				       F3RP70_M3FLNET_BUFCNT_STNINF_OFF,
				       stn_discard,
				       F3RP70_M3FLNET_STNINF_WORDS);
	if (ret)
		return ret;

	flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
						  F3RP70_M3FLNET_FLBUF_LINKSTS_OFF);
	ret = f3rp70_m3flnet_io_bus_dma_flc(flnet, flc_off,
					    mod->io_base + (u32)mod->wwin_off,
					    F3RP70_M3FLNET_FLMBUF_WORDS, true);
	if (!ret)
		ret = __f3rp70_m3flnet_io_flc_read(flnet, flc_off, (u16 *)&snap,
						   F3RP70_M3FLNET_FLMBUF_WORDS);

	/*
	 * Always attempt sprdend_ON after reading status node 255 so the
	 * module completes its handshake even if the DMA/FLC transfer failed.
	 */
	if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod) && !ret)
		ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
	if (ret)
		return ret;

	mutex_lock(&flnet->status_lock);
	flnet->link_sts[table_no] = snap;
	mutex_unlock(&flnet->status_lock);

	if (out)
		*out = snap;
	return 0;
}

static int f3rp70_m3flnet_io_burst_fragmented(struct f3rp70_m3flnet *flnet,
					      const struct f3rp70_m3flnet_mod_state *mod,
					      u32 win_off, u16 win_words,
					      u32 frag_off,
					      unsigned int flc_off,
					      unsigned int total_words,
					      bool is_read)
{
	unsigned int remaining = total_words;
	unsigned int cur_flc = flc_off;
	u16 fragment = 0;
	int ret;

	if (!remaining)
		return 0;
	if (!win_words)
		return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;

	while (remaining > 0U) {
		unsigned int chunk = f3rp70_m3flnet_table_next_chunk(remaining,
								     win_words);

		ret = f3rp70_m3flnet_io_bus_dma_flc(flnet, cur_flc,
						    mod->io_base + win_off,
						    chunk, is_read);
		if (ret)
			return ret;

		remaining -= chunk;
		cur_flc += chunk * sizeof(u16);
		if (remaining > 0U) {
			fragment++;
			ret = f3rp70_m3flnet_io_write16(flnet, mod, frag_off,
							&fragment, 1);
			if (ret)
				return ret;
		}
	}
	return 0;
}

int __f3rp70_m3flnet_io_read_com1_locked(struct f3rp70_m3flnet *flnet,
					 unsigned int table_no, u16 l_address,
					 u16 l_size)
{
	const struct f3rp70_m3flnet_mod_state *mod;
	unsigned int flc_off;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	if (!l_size)
		return 0;
	if ((u32)l_address + (u32)l_size > F3RP70_M3FLNET_COM1_MAX_WORDS)
		return -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;

	mod = &flnet->mods[table_no];
	flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
						  F3RP70_M3FLNET_FLBUF_L_RL_OFF +
						  (unsigned int)l_address *
						  sizeof(u16));
	return f3rp70_m3flnet_io_burst_fragmented(flnet, mod, mod->lwin_off,
						  mod->lwinsiz,
						  (u32)mod->bufcnt_off +
						  F3RP70_M3FLNET_BUFCNT_L_FRAG_OFF,
						  flc_off, l_size, true);
}

int __f3rp70_m3flnet_io_read_com2_locked(struct f3rp70_m3flnet *flnet,
					 unsigned int table_no, u16 w_address,
					 u16 w_size)
{
	const struct f3rp70_m3flnet_mod_state *mod;
	unsigned int flc_off;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	if (!w_size)
		return 0;
	if ((u32)w_address + (u32)w_size > F3RP70_M3FLNET_COM2_MAX_WORDS)
		return -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;

	mod = &flnet->mods[table_no];
	flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
						  F3RP70_M3FLNET_FLBUF_W_RG_OFF +
						  (unsigned int)w_address *
						  sizeof(u16));
	return f3rp70_m3flnet_io_burst_fragmented(flnet, mod, mod->wwin_off,
						  mod->wwinsiz,
						  (u32)mod->bufcnt_off +
						  F3RP70_M3FLNET_BUFCNT_W_FRAG_OFF,
						  flc_off, w_size, true);
}

int __f3rp70_m3flnet_io_refresh_myinf_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     struct f3rp70_m3flnet_myinf *out,
					     bool *changed)
{
	struct f3rp70_m3flnet_mod_state *mod;
	struct f3rp70_m3flnet_myinf myinf;
	unsigned int myinf_flc_off;
	bool diff;
	int ret;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	mod = &flnet->mods[table_no];
	ret = f3rp70_m3flnet_io_read16(flnet, mod,
				       (u32)mod->bufcnt_off +
				       F3RP70_M3FLNET_BUFCNT_MYINF_OFF,
				       (u16 *)&myinf,
				       sizeof(myinf) / sizeof(u16));
	if (ret)
		return ret;

	myinf_flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
							F3RP70_M3FLNET_FLBUF_MYINF_OFF);
	(void)__f3rp70_m3flnet_io_flc_write(flnet, myinf_flc_off,
					    (const u16 *)&myinf,
					    sizeof(myinf) / sizeof(u16));

	diff = memcmp(&mod->myinf, &myinf, sizeof(myinf)) != 0;
	if (diff) {
		mutex_lock(&flnet->status_lock);
		mod->myinf = myinf;
		mutex_unlock(&flnet->status_lock);
	}
	if (out)
		*out = myinf;
	if (changed)
		*changed = diff;
	return 0;
}

int __f3rp70_m3flnet_io_write_flcom12_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     u32 reln, unsigned int rel_flc_off,
					     u32 regn, unsigned int reg_flc_off,
					     bool defer_on_change)
{
	const struct f3rp70_m3flnet_mod_state *mod;
	struct f3rp70_m3flnet_myinf myinf;
	bool changed = false;
	u16 flag;
	int ret;

	if (table_no >= flnet->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	ret = __f3rp70_m3flnet_io_refresh_myinf_locked(flnet, table_no,
						       &myinf, &changed);
	if (ret)
		return ret;

	if (defer_on_change && changed)
		return 0;

	if ((!myinf.l_size || !reln) && (!myinf.w_size || !regn))
		return 0;

	mod = &flnet->mods[table_no];
	flag = F3RP70_M3FLNET_STROBE_ON;
	ret = f3rp70_m3flnet_io_write16(flnet, mod,
					(u32)mod->bufcnt_off +
					F3RP70_M3FLNET_BUFCNT_SPWRREQ_OFF,
					&flag, 1);
	if (ret)
		return ret;

	if (myinf.l_size && reln) {
		u16 l_cnt = (u16)min_t(u32, myinf.l_size, reln);

		ret = f3rp70_m3flnet_io_burst_fragmented(flnet, mod,
							 mod->lwin_off,
							 mod->lwinsiz,
							 (u32)mod->bufcnt_off +
							 F3RP70_M3FLNET_BUFCNT_L_FRAG_OFF,
							 rel_flc_off, l_cnt,
							 false);
	}

	if (!ret && myinf.w_size && regn) {
		u16 w_cnt = (u16)min_t(u32, myinf.w_size, regn);

		ret = f3rp70_m3flnet_io_burst_fragmented(flnet, mod,
							 mod->wwin_off,
							 mod->wwinsiz,
							 (u32)mod->bufcnt_off +
							 F3RP70_M3FLNET_BUFCNT_W_FRAG_OFF,
							 reg_flc_off, w_cnt,
							 false);
	}

	flag = F3RP70_M3FLNET_STROBE_OFF;
	if (f3rp70_m3flnet_io_write16(flnet, mod,
				      (u32)mod->bufcnt_off +
				      F3RP70_M3FLNET_BUFCNT_SPWRREQ_OFF,
				      &flag, 1) && !ret)
		ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;

	return ret;
}
