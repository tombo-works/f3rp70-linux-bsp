/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_PHY_DUMP_MMD_H
#define F3RP70_PHY_DUMP_MMD_H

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

#include "f3rp70_phy_dump_uapi.h"

enum f3rp70_phy_dump_mmd_stage {
	F3RP70_PHY_DUMP_MMD_STAGE_DEVAD,
	F3RP70_PHY_DUMP_MMD_STAGE_REGISTER,
	F3RP70_PHY_DUMP_MMD_STAGE_DATA_MODE,
	F3RP70_PHY_DUMP_MMD_STAGE_READ,
};

struct f3rp70_phy_dump_mmd_value {
	u8 devad;
	u16 reg;
	u16 value;
};

struct f3rp70_phy_dump_mmd_ops {
	int (*write)(void *context, u32 reg, u16 value);
	int (*read)(void *context, u32 reg);
};

extern const struct f3rp70_phy_dump_mmd_value
f3rp70_phy_dump_mmd_allowlist[F3RP70_PHY_DUMP_MMD_VALUE_COUNT];

bool f3rp70_phy_dump_mmd_supported_phy(unsigned int phy_addr, u32 phy_id);
int f3rp70_phy_dump_mmd_converter_addr(unsigned int phy_addr);
const char *f3rp70_phy_dump_mmd_stage_name(enum f3rp70_phy_dump_mmd_stage stage);
int f3rp70_phy_dump_mmd_read_snapshot(unsigned int phy_addr, u32 phy_id,
				      const struct f3rp70_phy_dump_mmd_ops *ops,
				      void *context,
				      struct f3rp70_phy_dump_mmd_value *values,
				      size_t *failed_index,
				      enum f3rp70_phy_dump_mmd_stage *failed_stage);

#endif
