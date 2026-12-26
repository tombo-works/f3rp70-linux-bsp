/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3CPU_H
#define F3RP70_M3CPU_H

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

/* Opaque handle for the active f3rp70-m3cpu instance. */
struct f3rp70_m3cpu;

/*
 * Acquire a counted reference to the currently registered f3rp70-m3cpu
 * instance. Intended for Level 3 upper communication servers (such as
 * f3rp70-m3mcom). Returns 0 on success, -EINVAL for NULL output, or -ENODEV
 * if f3rp70-m3cpu is not currently registered.
 */
int f3rp70_m3cpu_get_active(struct f3rp70_m3cpu **cpu);
void f3rp70_m3cpu_put(struct f3rp70_m3cpu *cpu);

/*
 * Push an 8-byte M-command response event (COD_MCOMRP 0x91/0x01) to the
 * target CPU slot's DCA ring (local COM for self slot, remote COM 16-bit
 * bus access for peer slots 1..4) and assert its CPU IRQ.
 *
 * Returns 0 on success, -EINVAL for invalid handle/slot, -ENODEV if the
 * handle has been unpublished, -ENXIO if the target peer CPU slot is absent,
 * or a negative errno / negated bank 1 bus error code (-F3RP70_BUS_ERR_*)
 * from f3rp70-bus.
 */
int f3rp70_m3cpu_send_mcom_event(struct f3rp70_m3cpu *cpu,
				 unsigned int target_slot, u16 req_id);

#endif
