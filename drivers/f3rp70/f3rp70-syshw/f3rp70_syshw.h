/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_SYSHW_H
#define F3RP70_SYSHW_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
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

struct device;
struct f3rp70_syshw;

enum f3rp70_syshw_led_id {
	F3RP70_SYSHW_LED_RUN,
	F3RP70_SYSHW_LED_ALM,
	F3RP70_SYSHW_LED_ERR,
	F3RP70_SYSHW_LED_U1,
	F3RP70_SYSHW_LED_U2,
	F3RP70_SYSHW_LED_U3,
	F3RP70_SYSHW_LED_OS,
	F3RP70_SYSHW_LED_SD1,
	F3RP70_SYSHW_LED_SD2,
	F3RP70_SYSHW_LED_COUNT,
};

/*
 * Legacy 4.14 M3SC_SHOW_REG dumps only the first 64 dwords (256 bytes) of the
 * 4 KiB DT "brm" MMIO window.
 */
#define F3RP70_SYSHW_BRM_WORDS 64U

/* Sleepable operations. A handle survives unbind, but then returns -ENODEV. */
int f3rp70_syshw_get(struct device *supplier, struct f3rp70_syshw **syshw);
void f3rp70_syshw_put(struct f3rp70_syshw *syshw);
int f3rp70_syshw_read_leds(struct f3rp70_syshw *syshw, u32 *values);
int f3rp70_syshw_update_leds(struct f3rp70_syshw *syshw, u32 mask, u32 values);
int f3rp70_syshw_read_mode(struct f3rp70_syshw *syshw, u32 *value);
int f3rp70_syshw_read_battery(struct f3rp70_syshw *syshw, u32 *value);
int f3rp70_syshw_read_brm(struct f3rp70_syshw *syshw,
			  u32 values[F3RP70_SYSHW_BRM_WORDS]);
int f3rp70_syshw_get_brm_phys_base(struct f3rp70_syshw *syshw, u64 *phys_base);

#endif
