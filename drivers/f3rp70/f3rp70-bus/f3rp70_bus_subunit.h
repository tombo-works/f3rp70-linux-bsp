/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_BUS_SUBUNIT_H
#define F3RP70_BUS_SUBUNIT_H

#include "f3rp70_bus_access.h"

/*
 * Pure logic for extension-unit (subunit) discovery, IOGA/MAF/DIO/SREG/LREG
 * decoding, MOD/IOT table updates, and add-on CPU IOT synchronization.
 * Mirrors legacy 4.14 f3rp7x_subunit.c and f3rp7x_bus_irq.c (searchIoInterrupt
 * / LR dummy read) without direct __iomem dereference or cross-driver links.
 */

/* Legacy F3IOMOD_T mdtyp1 / mdtyp2 flags (f3rp7x_common.h). */
#define F3RP70_BUS_SUB_TYP_DIO		0x0001U
#define F3RP70_BUS_SUB_TYP_NDIO		0x0101U
#define F3RP70_BUS_SUB_TYP_SREG		0x0002U
#define F3RP70_BUS_SUB_TYP_LREG		0x0004U
#define F3RP70_BUS_SUB_TYP_CMND		0x0008U
#define F3RP70_BUS_SUB_TYP_ECMND	0x0108U
#define F3RP70_BUS_SUB_TYP_PLNK		0x0010U
#define F3RP70_BUS_SUB_TYP_LNK		0x0020U
#define F3RP70_BUS_SUB_TYP_ELNK		0x0120U
#define F3RP70_BUS_SUB_TYP_BST		0x0040U
#define F3RP70_BUS_SUB_TYP_LBST		0x0080U

#define F3RP70_BUS_SUB_TYP_IN		0x0001U
#define F3RP70_BUS_SUB_TYP_OUT		0x0002U
#define F3RP70_BUS_SUB_TYP_IO		0x0003U
#define F3RP70_BUS_SUB_TYP_INTR		0x8000U

/* Legacy F3NMOINF wInf[0] bitmasks (little-endian ARM32, f3rp7x_io.h). */
#define F3RP70_BUS_MDIF0_ID_FLAG	0x0001U
#define F3RP70_BUS_MDIF0_LINK		0x0002U
#define F3RP70_BUS_MDIF0_PC_LINK	0x0004U
#define F3RP70_BUS_MDIF0_CT_FLAG	0x0008U
#define F3RP70_BUS_MDIF0_S_FLAG		0x0010U
#define F3RP70_BUS_MDIF0_A_FLAG		0x0020U
#define F3RP70_BUS_MDIF0_M_FLAG		0x0040U
#define F3RP70_BUS_MDIF0_C_FLAG		0x0080U
#define F3RP70_BUS_MDIF0_D_TYPE_SHIFT	8U
#define F3RP70_BUS_MDIF0_D_TYPE_MASK	0x0700U
#define F3RP70_BUS_MDIF0_IR_CARD	0x0800U
#define F3RP70_BUS_MDIF0_OU_CARD	0x1000U
#define F3RP70_BUS_MDIF0_IN_CARD	0x2000U
#define F3RP70_BUS_MDIF0_CH_SHIFT	14U
#define F3RP70_BUS_MDIF0_CH_MASK	0xc000U

/* Legacy F3NMOINF wInf[1] bitmasks (little-endian ARM32, f3rp7x_io.h). */
#define F3RP70_BUS_MDIF1_ELINK		0x0001U
#define F3RP70_BUS_MDIF1_EC_FLAG	0x0002U
#define F3RP70_BUS_MDIF1_BURST_INH	0x0004U
#define F3RP70_BUS_MDIF1_LINK_BURST	0x0008U
#define F3RP70_BUS_MDIF1_IO_SIZ_SHIFT	14U
#define F3RP70_BUS_MDIF1_IO_SIZ_MASK	0xc000U

/* Legacy F3DIO / F3SREG / F3LREG register layout offsets (f3rp7x_subunit.h). */
#define F3RP70_BUS_DIO_ID_OFF		0x10U
#define F3RP70_BUS_DIO_INT_MASK_OFF	0x20U
#define F3RP70_BUS_DIO_INT_STATUS_OFF	0x30U
#define F3RP70_BUS_DIO_X_REL_OFF	0x40U
#define F3RP70_BUS_DIO_Y_REL_OFF	0x60U
#define F3RP70_BUS_DIO_MODE_OFF		0x08U
#define F3RP70_BUS_DIO_MODE_BYTES	0x18U

#define F3RP70_BUS_SREG_DATA_OFF	0x40U
#define F3RP70_BUS_SREG_DATA_BYTES	64U
#define F3RP70_BUS_SREG_X_REL_OFF	0x50U
#define F3RP70_BUS_SREG_Y_REL_OFF	0x54U
#define F3RP70_BUS_SREG_INT_MASK_OFF	0x5cU
#define F3RP70_BUS_SREG_INT_STATUS_OFF	0x5eU
#define F3RP70_BUS_SREG_MODE_OFF	0x60U
#define F3RP70_BUS_SREG_MODE_BYTES	0x20U

#define F3RP70_BUS_LREG_WORDS		27U
#define F3RP70_BUS_LREG_ID_OFF		0x08U
#define F3RP70_BUS_LREG_BANK_OFF	0x0cU
#define F3RP70_BUS_LREG_LNK_INF_OFF	0x32U

/* Per-slot MAF window history so power-cycled subunits reclaim prior windows. */
struct f3rp70_bus_subunit_maf_slot {
	u32 mdnm;
	u32 ioad;
	u32 win_size;
};

struct f3rp70_bus_subunit_maf_cache {
	struct f3rp70_bus_subunit_maf_slot slots[F3RP70_BUS_UNITS][F3RP70_BUS_SLOTS];
};

int f3rp70_bus_subunit_lr_dummy_read(const struct f3rp70_bus_mmio_ops *ops);
int f3rp70_bus_subunit_probe_stray_lr(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int self_slot,
				      unsigned int *unit_mask_out);
int f3rp70_bus_subunit_scan_unit(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int unit,
				 struct f3rp70_bus_subunit_maf_cache *cache,
				 bool *changed);
int f3rp70_bus_subunit_sync_unit(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int unit, bool *changed);

#endif
