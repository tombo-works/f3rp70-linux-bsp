/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3FLNET_TABLE_H
#define F3RP70_M3FLNET_TABLE_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

#include "f3rp70_m3flnet_regs.h"
#include "f3rp70_m3flnet_uapi.h"

struct f3rp70_m3flnet_myinf {
	u16 l_address;
	u16 l_size;
	u16 w_address;
	u16 w_size;
};

struct f3rp70_m3flnet_stninf {
	u16 buff;
	u16 l_address;
	u16 l_size;
	u16 w_address;
	u16 w_size;
};

struct f3rp70_m3flnet_lx02_layout {
	u16 myndno;
	u16 cpusts_off;
	u16 bufcnt_off;
	u16 lwin_off;
	u16 lwinsiz;
	u16 wwin_off;
	u16 wwinsiz;
};

struct f3rp70_m3flnet_sys_plan {
	u16 sys_no_inf[F3RP70_M3FLNET_SYS_SLOTS];
	u8 slots[F3RP70_M3FLNET_MAX_MODULES];
	u8 sys_nos[F3RP70_M3FLNET_MAX_MODULES];
	unsigned int modnum;
};

bool f3rp70_m3flnet_table_is_flnet_module(u16 cardid, u16 type);
int f3rp70_m3flnet_table_plan_sys_no(s32 flag,
				     const u16 sys_no_pos[F3RP70_M3FLNET_SYS_SLOTS],
				     const bool present_slots[F3RP70_M3FLNET_SLOT_ARRAY_LEN],
				     struct f3rp70_m3flnet_sys_plan *plan);
int f3rp70_m3flnet_table_find_sys(const u8 sys_nos[F3RP70_M3FLNET_MAX_MODULES],
				  unsigned int modnum, s32 sys_no);
int f3rp70_m3flnet_table_parse_lx02(const u16 raw[F3RP70_M3FLNET_LX02_WORDS],
				    u32 io_window_bytes,
				    struct f3rp70_m3flnet_lx02_layout *out);
int f3rp70_m3flnet_table_validate_almerr(u16 almerr);
int f3rp70_m3flnet_table_validate_runstp(u16 runstp);
u16 f3rp70_m3flnet_table_encode_com_errcode(u16 errcode);
bool f3rp70_m3flnet_table_stn_within_bounds(u16 node,
					    const struct f3rp70_m3flnet_stninf *stn,
					    u16 ldevsiz, u16 wdevsiz);
bool f3rp70_m3flnet_table_visited_test_set(u16 rdstn[F3RP70_M3FLNET_NODE_WORDS],
					   u16 node);
s32 f3rp70_m3flnet_table_link_relay_no(u8 sys_no, u16 l_address);
s32 f3rp70_m3flnet_table_link_reg_no(u8 sys_no, u16 w_address);
unsigned int f3rp70_m3flnet_table_flc_offset(unsigned int table_no,
					     unsigned int member_off);
unsigned int f3rp70_m3flnet_table_next_chunk(unsigned int remaining,
					     unsigned int win_words);

#endif
