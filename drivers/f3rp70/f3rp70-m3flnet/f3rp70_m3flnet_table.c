// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/string.h>
#else
#include <string.h>
#endif

#include "f3rp70_m3flnet_table.h"

bool f3rp70_m3flnet_table_is_flnet_module(u16 cardid, u16 type)
{
	return cardid != 0U &&
	       (type & F3RP70_M3FLNET_TYP_MASK) == F3RP70_M3FLNET_TYP_MASK;
}

int f3rp70_m3flnet_table_plan_sys_no(s32 flag,
				     const u16 sys_no_pos[F3RP70_M3FLNET_SYS_SLOTS],
				     const bool present_slots[F3RP70_M3FLNET_SLOT_ARRAY_LEN],
				     struct f3rp70_m3flnet_sys_plan *plan)
{
	unsigned int i, j;

	if (!present_slots || !plan)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	memset(plan, 0, sizeof(*plan));

	if (flag == F3RP70_M3FLNET_SET_SYS_AUTO) {
		/*
		 * Legacy auto-scan skips CPU slot 1, registers up to 2 modules,
		 * and intentionally succeeds with modnum == 0 when none exist
		 * (asymmetric with manual flag == 1, which rejects empty lists).
		 */
		for (i = F3RP70_M3FLNET_AUTO_MIN_SLOT;
		     i <= F3RP70_M3FLNET_SLOT_COUNT; i++) {
			if (!present_slots[i])
				continue;
			plan->sys_no_inf[plan->modnum] = (u16)i;
			plan->slots[plan->modnum] = (u8)i;
			plan->sys_nos[plan->modnum] = (u8)(plan->modnum + 1U);
			plan->modnum++;
			if (plan->modnum == F3RP70_M3FLNET_MAX_MODULES)
				break;
		}
		return 0;
	}

	if (flag != F3RP70_M3FLNET_SET_SYS_MANUAL || !sys_no_pos)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	for (i = 0; i < F3RP70_M3FLNET_SYS_SLOTS; i++) {
		u16 slot = sys_no_pos[i];

		if (!slot)
			continue;
		if (slot < F3RP70_M3FLNET_MIN_SLOT ||
		    slot > F3RP70_M3FLNET_SLOT_COUNT)
			return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		if (!present_slots[slot])
			return -F3RP70_M3FLNET_ERR_DEVICE_MISMATCH;
		for (j = 0; j < plan->modnum; j++) {
			if (plan->slots[j] == slot)
				return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		}
		if (plan->modnum >= F3RP70_M3FLNET_MAX_MODULES) {
			memset(plan, 0, sizeof(*plan));
			return -F3RP70_M3FLNET_ERR_DEVICE_NUMBER_OVER;
		}
		plan->sys_no_inf[i] = slot;
		plan->slots[plan->modnum] = (u8)slot;
		plan->sys_nos[plan->modnum] = (u8)(i + 1U);
		plan->modnum++;
	}

	if (!plan->modnum)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	return 0;
}

int f3rp70_m3flnet_table_find_sys(const u8 sys_nos[F3RP70_M3FLNET_MAX_MODULES],
				  unsigned int modnum, s32 sys_no)
{
	unsigned int i;

	if (!sys_nos || sys_no < 1 || sys_no > (s32)F3RP70_M3FLNET_SYS_SLOTS)
		return -1;
	if (modnum > F3RP70_M3FLNET_MAX_MODULES)
		modnum = F3RP70_M3FLNET_MAX_MODULES;

	for (i = 0; i < modnum; i++) {
		if (sys_nos[i] == (u8)sys_no)
			return (int)i;
	}
	return -1;
}

static bool f3rp70_m3flnet_table_range_ok(u32 off, u32 bytes, u32 win_bytes)
{
	return (off & 1U) == 0U && bytes > 0U && off <= win_bytes &&
	       bytes <= win_bytes - off;
}

int f3rp70_m3flnet_table_parse_lx02(const u16 raw[F3RP70_M3FLNET_LX02_WORDS],
				    u32 io_window_bytes,
				    struct f3rp70_m3flnet_lx02_layout *out)
{
	struct f3rp70_m3flnet_lx02_layout parsed;

	if (!raw || !out || !io_window_bytes)
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	parsed.myndno = raw[F3RP70_M3FLNET_LX02_MYSTN_IDX];
	parsed.cpusts_off = raw[F3RP70_M3FLNET_LX02_CPUSTSAD_IDX];
	parsed.bufcnt_off = raw[F3RP70_M3FLNET_LX02_BUFCNTAD_IDX];
	parsed.lwin_off = raw[F3RP70_M3FLNET_LX02_RLBUFAD_IDX];
	parsed.lwinsiz = raw[F3RP70_M3FLNET_LX02_RLBUFSZ_IDX];
	parsed.wwin_off = raw[F3RP70_M3FLNET_LX02_RGBUFAD_IDX];
	parsed.wwinsiz = raw[F3RP70_M3FLNET_LX02_RGBUFSZ_IDX];

	if (parsed.wwinsiz < F3RP70_M3FLNET_FLMBUF_WORDS ||
	    !f3rp70_m3flnet_table_range_ok(parsed.cpusts_off,
					   F3RP70_M3FLNET_CPUSTS_SIZE,
					   io_window_bytes) ||
	    !f3rp70_m3flnet_table_range_ok(parsed.bufcnt_off,
					   F3RP70_M3FLNET_BUFCNT_SIZE,
					   io_window_bytes) ||
	    !f3rp70_m3flnet_table_range_ok(parsed.lwin_off,
					   (u32)parsed.lwinsiz * sizeof(u16),
					   io_window_bytes) ||
	    !f3rp70_m3flnet_table_range_ok(parsed.wwin_off,
					   (u32)parsed.wwinsiz * sizeof(u16),
					   io_window_bytes))
		return -F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR;

	*out = parsed;
	return 0;
}

int f3rp70_m3flnet_table_validate_almerr(u16 almerr)
{
	if (almerr & F3RP70_M3FLNET_ALMERR_INVALID_MASK)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	return 0;
}

int f3rp70_m3flnet_table_validate_runstp(u16 runstp)
{
	if (runstp & F3RP70_M3FLNET_RUNSTP_INVALID_MASK)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	return 0;
}

/*
 * Match legacy 4.14 writeFLComStatus_k: swap errcode bytes to module order
 * and clear reserved bits [7:4] before writing CPUSTS_T.mysts.errcode.
 */
u16 f3rp70_m3flnet_table_encode_com_errcode(u16 errcode)
{
	u16 swapped = (u16)((errcode << 8) |
			    ((errcode >> 8) & F3RP70_M3FLNET_ERRCODE_LOW_MASK));

	return swapped & F3RP70_M3FLNET_COM_ERRCODE_MASK;
}

bool f3rp70_m3flnet_table_stn_within_bounds(u16 node,
					    const struct f3rp70_m3flnet_stninf *stn,
					    u16 ldevsiz, u16 wdevsiz)
{
	u32 l_cap, w_cap;

	if (!stn || node < F3RP70_M3FLNET_MIN_NODE ||
	    node > F3RP70_M3FLNET_MAX_NODES)
		return false;

	l_cap = ldevsiz < F3RP70_M3FLNET_COM1_MAX_WORDS ?
		ldevsiz : F3RP70_M3FLNET_COM1_MAX_WORDS;
	w_cap = wdevsiz < F3RP70_M3FLNET_COM2_MAX_WORDS ?
		wdevsiz : F3RP70_M3FLNET_COM2_MAX_WORDS;

	if (stn->l_size &&
	    ((u32)stn->l_address + (u32)stn->l_size > l_cap))
		return false;
	if (stn->w_size &&
	    ((u32)stn->w_address + (u32)stn->w_size > w_cap))
		return false;
	return true;
}

/*
 * Track visited FL-net nodes (1..255, including status node 255) in a 256-bit
 * bitmap using direct node/16 and node%16 indexing (bit 0 is unused).
 */
bool f3rp70_m3flnet_table_visited_test_set(u16 rdstn[F3RP70_M3FLNET_NODE_WORDS],
					   u16 node)
{
	u16 mask;
	unsigned int idx;

	if (!rdstn || node < F3RP70_M3FLNET_MIN_NODE ||
	    node > F3RP70_M3FLNET_STATUS_NODE)
		return true;

	idx = node / F3RP70_M3FLNET_BITS_PER_WORD;
	mask = (u16)(1U << (node % F3RP70_M3FLNET_BITS_PER_WORD));
	if (rdstn[idx] & mask)
		return true;
	rdstn[idx] |= mask;
	return false;
}

s32 f3rp70_m3flnet_table_link_relay_no(u8 sys_no, u16 l_address)
{
	return (s32)((u32)(sys_no - 1U) * F3RP70_M3FLNET_LINK_SYS_STRIDE +
		     (u32)l_address * F3RP70_M3FLNET_BITS_PER_WORD +
		     F3RP70_M3FLNET_LINK_DEV_ORIGIN);
}

s32 f3rp70_m3flnet_table_link_reg_no(u8 sys_no, u16 w_address)
{
	return (s32)((u32)(sys_no - 1U) * F3RP70_M3FLNET_LINK_SYS_STRIDE +
		     (u32)w_address + F3RP70_M3FLNET_LINK_DEV_ORIGIN);
}

unsigned int f3rp70_m3flnet_table_flc_offset(unsigned int table_no,
					     unsigned int member_off)
{
	return table_no * F3RP70_M3FLNET_FLC_SYS_STRIDE + member_off;
}

unsigned int f3rp70_m3flnet_table_next_chunk(unsigned int remaining,
					     unsigned int win_words)
{
	if (!remaining || !win_words)
		return 0;
	return remaining > win_words ? win_words : remaining;
}
