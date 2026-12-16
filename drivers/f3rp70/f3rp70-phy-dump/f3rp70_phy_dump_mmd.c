// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#ifdef __KERNEL__
#include <linux/build_bug.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/micrel_phy.h>
#include <linux/mii.h>
#else
#include <assert.h>
#include <errno.h>

#define ARRAY_SIZE(a)		(sizeof(a) / sizeof((a)[0]))
#define MICREL_PHY_ID_MASK	F3RP70_PHY_DUMP_KSZ9031_ID_MASK
#define PHY_ID_KSZ9031		F3RP70_PHY_DUMP_KSZ9031_ID
#define MII_MMD_CTRL		13U
#define MII_MMD_DATA		14U
#define MII_MMD_CTRL_NOINCR	0x4000U
#endif

#include "f3rp70_phy_dump_mmd.h"

static_assert(MICREL_PHY_ID_MASK == F3RP70_PHY_DUMP_KSZ9031_ID_MASK,
	      "KSZ9031 mask must match UAPI");
static_assert(PHY_ID_KSZ9031 == F3RP70_PHY_DUMP_KSZ9031_ID,
	      "KSZ9031 ID must match UAPI");

const struct f3rp70_phy_dump_mmd_value
f3rp70_phy_dump_mmd_allowlist[F3RP70_PHY_DUMP_MMD_VALUE_COUNT] =
	F3RP70_PHY_DUMP_MMD_ALLOWLIST_INIT;

static_assert(ARRAY_SIZE(f3rp70_phy_dump_mmd_allowlist) ==
	      F3RP70_PHY_DUMP_MMD_VALUE_COUNT,
	      "allowlist length must match F3RP70_PHY_DUMP_MMD_VALUE_COUNT");

/*
 * KSZ9031 Clause 45 over Clause 22 indirect MMD read sequence:
 *   1. MII_MMD_CTRL <- devad (address mode)
 *   2. MII_MMD_DATA <- reg
 *   3. MII_MMD_CTRL <- devad | MII_MMD_CTRL_NOINCR (data mode, no post-incr)
 *   4. MII_MMD_DATA -> value
 * Caller must hold the MDIO bus lock across all four steps.
 */
static int f3rp70_phy_dump_mmd_read_one(const struct f3rp70_phy_dump_mmd_ops *ops,
					void *context,
					struct f3rp70_phy_dump_mmd_value *value,
					enum f3rp70_phy_dump_mmd_stage *failed_stage)
{
	int result;

	result = ops->write(context, MII_MMD_CTRL, value->devad);
	if (result < 0) {
		*failed_stage = F3RP70_PHY_DUMP_MMD_STAGE_DEVAD;
		return result;
	}

	result = ops->write(context, MII_MMD_DATA, value->reg);
	if (result < 0) {
		*failed_stage = F3RP70_PHY_DUMP_MMD_STAGE_REGISTER;
		return result;
	}

	result = ops->write(context, MII_MMD_CTRL,
			    value->devad | MII_MMD_CTRL_NOINCR);
	if (result < 0) {
		*failed_stage = F3RP70_PHY_DUMP_MMD_STAGE_DATA_MODE;
		return result;
	}

	result = ops->read(context, MII_MMD_DATA);
	if (result < 0) {
		*failed_stage = F3RP70_PHY_DUMP_MMD_STAGE_READ;
		return result;
	}

	value->value = result;
	return 0;
}

bool f3rp70_phy_dump_mmd_supported_phy(unsigned int phy_addr, u32 phy_id)
{
	if ((phy_addr != F3RP70_PHY_DUMP_PHY_ADDR_ETH0 &&
	     phy_addr != F3RP70_PHY_DUMP_PHY_ADDR_ETH1) ||
	    (phy_id & MICREL_PHY_ID_MASK) != PHY_ID_KSZ9031)
		return false;

	return true;
}

int f3rp70_phy_dump_mmd_converter_addr(unsigned int phy_addr)
{
	if (phy_addr == F3RP70_PHY_DUMP_PHY_ADDR_ETH0)
		return F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH0;
	if (phy_addr == F3RP70_PHY_DUMP_PHY_ADDR_ETH1)
		return F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH1;
	return -ENODEV;
}

const char *f3rp70_phy_dump_mmd_stage_name(enum f3rp70_phy_dump_mmd_stage stage)
{
	switch (stage) {
	case F3RP70_PHY_DUMP_MMD_STAGE_DEVAD:
		return "devad";
	case F3RP70_PHY_DUMP_MMD_STAGE_REGISTER:
		return "register";
	case F3RP70_PHY_DUMP_MMD_STAGE_DATA_MODE:
		return "data-mode";
	case F3RP70_PHY_DUMP_MMD_STAGE_READ:
		return "read";
	default:
		return "unknown";
	}
}

int f3rp70_phy_dump_mmd_read_snapshot(unsigned int phy_addr, u32 phy_id,
				      const struct f3rp70_phy_dump_mmd_ops *ops,
				      void *context,
				      struct f3rp70_phy_dump_mmd_value *values,
				      size_t *failed_index,
				      enum f3rp70_phy_dump_mmd_stage *failed_stage)
{
	size_t index;
	int result;

	*failed_index = F3RP70_PHY_DUMP_MMD_VALUE_COUNT;
	if (!f3rp70_phy_dump_mmd_supported_phy(phy_addr, phy_id))
		return -ENODEV;

	for (index = 0; index < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; index++) {
		values[index] = f3rp70_phy_dump_mmd_allowlist[index];
		result = f3rp70_phy_dump_mmd_read_one(ops, context,
						      &values[index],
						      failed_stage);
		if (result < 0) {
			*failed_index = index;
			return result;
		}
	}

	return 0;
}
