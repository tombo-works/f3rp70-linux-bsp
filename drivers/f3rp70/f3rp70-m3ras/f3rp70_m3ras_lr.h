/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3RAS_LR_H
#define F3RP70_M3RAS_LR_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
#include <stddef.h>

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

#include "f3rp70_m3ras_uapi.h"

#define F3RP70_M3RAS_LR_SLOTS		16U
#define F3RP70_M3RAS_LR_UNITS		8U

/*
 * Legacy 4.14 f3rp7x_ras.h bit masks for WORDSWAP(SuIordl(mod.ioad + 0x40)).
 * RDY1/RDY2/ENA are active-low (0 = ready / port 2 enabled); ERR1/ERR2 store
 * active-low packed (unit[7:4] | slot[3:0]).
 */
#define F3RP70_M3RAS_LR_RDY1		0x80000000U
#define F3RP70_M3RAS_LR_FAIL1		0x40000000U
#define F3RP70_M3RAS_LR_CD1		0x20000000U
#define F3RP70_M3RAS_LR_LOOP		0x10000000U
#define F3RP70_M3RAS_LR_ID_MASK		0x0f000000U
#define F3RP70_M3RAS_LR_ERR1_MASK	0x00ff0000U
#define F3RP70_M3RAS_LR_ERR1_SHIFT	16U
#define F3RP70_M3RAS_LR_RDY2		0x00008000U
#define F3RP70_M3RAS_LR_FAIL2		0x00004000U
#define F3RP70_M3RAS_LR_CD2		0x00002000U
#define F3RP70_M3RAS_LR_ENA		0x00001000U
#define F3RP70_M3RAS_LR_ERR2_MASK	0x000000ffU

#define F3RP70_M3RAS_LR_ERR_UNIT_SHIFT	4U
#define F3RP70_M3RAS_LR_ERR_UNIT_MASK	0x0fU
#define F3RP70_M3RAS_LR_ERR_SLOT_MASK	0x0fU

struct f3rp70_m3ras_lr_state {
	/* Sticky ready bitmask indexed directly by 0-based Unit 0 slot (0..15). */
	u16 ready_mask;
};

void f3rp70_m3ras_lr_init(struct f3rp70_m3ras_lr_state *state);
int f3rp70_m3ras_lr_eval_slot(struct f3rp70_m3ras_lr_state *state,
			      unsigned int slot, u32 status_word,
			      struct m3ras_lr_status *out);

#endif
