/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3DEV_H
#define F3RP70_M3DEV_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

#include "f3rp70_m3dev_uapi.h"

/* Opaque handle for the active f3rp70-m3dev instance. */
struct f3rp70_m3dev;

/*
 * Acquire a counted reference to the currently registered f3rp70-m3dev
 * instance. Intended for Level 3 upper communication servers (such as
 * f3rp70-m3mcom). Returns 0 on success, -EINVAL for NULL output, or -ENODEV
 * if f3rp70-m3dev is not currently registered.
 */
int f3rp70_m3dev_get_active(struct f3rp70_m3dev **dev);
void f3rp70_m3dev_put(struct f3rp70_m3dev *dev);

/*
 * Internal device (I relay / D register) R/W APIs.
 * Device numbers are 1-based; relay word APIs pack 16 relays per u16,
 * relay_b APIs use 1 byte (0/1) per relay.
 *
 * Returns 0 on success, -EINVAL for NULL handle/buffer, -ENODEV if the
 * handle has been unpublished or the backing SRAM is unavailable, or the
 * 4.14-compatible negative m3dev error code (e.g. -392/-393/-396/-397/-398).
 */
int f3rp70_m3dev_read_internal_relay(struct f3rp70_m3dev *dev,
				     s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_internal_relay(struct f3rp70_m3dev *dev,
				      s32 no, s32 num, const u16 *in);
int f3rp70_m3dev_read_internal_relay_b(struct f3rp70_m3dev *dev,
				       s32 no, s32 num, u8 *out);
int f3rp70_m3dev_write_internal_relay_b(struct f3rp70_m3dev *dev,
					s32 no, s32 num, const u8 *in);
int f3rp70_m3dev_read_internal_reg(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_internal_reg(struct f3rp70_m3dev *dev,
				    s32 no, s32 num, const u16 *in);

/*
 * Shared / common device (E relay / R register) R/W APIs backed by CPU CRA
 * through f3rp70-bus. Same numbering and return-code conventions as above.
 */
int f3rp70_m3dev_read_com_relay(struct f3rp70_m3dev *dev,
				s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_com_relay(struct f3rp70_m3dev *dev,
				 s32 no, s32 num, const u16 *in);
int f3rp70_m3dev_read_com_relay_b(struct f3rp70_m3dev *dev,
				  s32 no, s32 num, u8 *out);
int f3rp70_m3dev_write_com_relay_b(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, const u8 *in);
int f3rp70_m3dev_read_com_reg(struct f3rp70_m3dev *dev,
			      s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_com_reg(struct f3rp70_m3dev *dev,
			       s32 no, s32 num, const u16 *in);

/*
 * Link device (L relay / W register) config and R/W APIs across 8 systems
 * (no = sys * 10000 + pos). Backed by kernel RAM and intended for Level 3
 * upper communication servers (such as f3rp70-m3mcom and f3rp70-m3flnet).
 */
#define F3RP70_M3DEV_LINK_SYSTEM_COUNT	F3RP70_M3DEV_LINK_SYSTEMS

int f3rp70_m3dev_set_link_config(struct f3rp70_m3dev *dev,
				 const u16 relay_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
				 const u16 register_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT]);
int f3rp70_m3dev_get_link_config(struct f3rp70_m3dev *dev,
				 u16 relay_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
				 u16 register_count[F3RP70_M3DEV_LINK_SYSTEM_COUNT]);
int f3rp70_m3dev_read_link_relay(struct f3rp70_m3dev *dev,
				 s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_link_relay(struct f3rp70_m3dev *dev,
				  s32 no, s32 num, const u16 *in);
int f3rp70_m3dev_read_link_relay_b(struct f3rp70_m3dev *dev,
				   s32 no, s32 num, u8 *out);
int f3rp70_m3dev_write_link_relay_b(struct f3rp70_m3dev *dev,
				    s32 no, s32 num, const u8 *in);
int f3rp70_m3dev_read_link_reg(struct f3rp70_m3dev *dev,
			       s32 no, s32 num, u16 *out);
int f3rp70_m3dev_write_link_reg(struct f3rp70_m3dev *dev,
				s32 no, s32 num, const u16 *in);

#endif
