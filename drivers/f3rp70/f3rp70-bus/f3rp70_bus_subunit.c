// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/types.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "f3rp70_bus_subunit.h"

#define F3RP70_BUS_SUB_LR_MOD_ID	0x0200U
#define F3RP70_BUS_SUB_LR01_SUBID	0x0100U
#define F3RP70_BUS_SUB_LR02_SUBID	0x0200U
#define F3RP70_BUS_SUB_LR20_SUBID	0x0700U
#define F3RP70_BUS_SUB_LR01_NAME	0x4c523031U /* "LR01" */
#define F3RP70_BUS_SUB_LR02_NAME	0x4c523032U /* "LR02" */
#define F3RP70_BUS_SUB_LR20_NAME	0x4c523230U /* "LR20" */
#define F3RP70_BUS_SUB_LU01_ID		0x06U
#define F3RP70_BUS_SUB_LU01_NAME	0x4c553031U /* "LU01" */

#define F3RP70_BUS_SUB_XH_ID		0x4dU
#define F3RP70_BUS_SUB_YD14_ID		0x1eU
#define F3RP70_BUS_SUB_XP02_ID		0x0cU
#define F3RP70_BUS_SUB_XP01_ID		0x1cU

#define F3RP70_BUS_SUB_DTYPE_DIO1	0U
#define F3RP70_BUS_SUB_DTYPE_C32_2	5U
#define F3RP70_BUS_SUB_DTYPE_DIO3	6U
#define F3RP70_BUS_SUB_DTYPE_DIO2	7U

#define F3RP70_BUS_SUB_CARD_MAF_BIT	0x8000U
#define F3RP70_BUS_SUB_CARD_NO_BANK_BIT	0x4000U
#define F3RP70_BUS_SUB_MODFC1_REMAP	0x0010U
#define F3RP70_BUS_SUB_SCADST_BUSY	0x10U
#define F3RP70_BUS_SUB_SCADST_DONE	0x01U
#define F3RP70_BUS_SUB_IOBFEN_MULTI	0x40U
#define F3RP70_BUS_SUB_WD_RELAY_MASK	0x3040U
#define F3RP70_BUS_SUB_BAD_MDIF1	0x5555U
#define F3RP70_BUS_SUB_MIN_MAF_WINDOW	0x0800U
#define F3RP70_BUS_SUB_ISR_FAIL_MASK	0x10U
#define F3RP70_BUS_SUB_PLNK_WORDS	6U

struct f3rp70_bus_sub_ioid {
	u8 id;
	u16 name;
};

static const struct f3rp70_bus_sub_ioid f3rp70_bus_sub_ioidtbl[] = {
	{ 0x0b, ('A' << 8) | 'D' },
	{ 0x4b, ('D' << 8) | 'A' },
	{ 0x0c, ('X' << 8) | 'P' },
	{ 0x1c, ('X' << 8) | 'P' },
	{ 0x4c, ('Y' << 8) | 'P' },
	{ 0x0d, ('X' << 8) | 'D' },
	{ 0x1d, ('X' << 8) | 'A' },
	{ 0x3d, ('X' << 8) | 'C' },
	{ 0x4d, ('X' << 8) | 'H' },
	{ 0x0e, ('Y' << 8) | 'D' },
	{ 0x1e, ('Y' << 8) | 'D' },
	{ 0x2e, ('Y' << 8) | 'A' },
	{ 0x3e, ('Y' << 8) | 'C' },
	{ 0x7f, ('W' << 8) | 'D' },
	{ 0x04, ('S' << 8) | 'A' },
	{ 0x14, ('S' << 8) | 'B' },
	{ 0x24, ('S' << 8) | 'C' },
	{ 0x34, ('S' << 8) | 'D' },
	{ 0x44, ('S' << 8) | 'E' },
	{ 0x54, ('S' << 8) | 'F' },
	{ 0x64, ('S' << 8) | 'G' },
	{ 0x75, ('S' << 8) | 'H' },
	{ 0x05, ('S' << 8) | 'J' },
	{ 0x15, ('S' << 8) | 'K' },
	{ 0x25, ('S' << 8) | 'L' },
	{ 0x35, ('S' << 8) | 'M' },
	{ 0x45, ('S' << 8) | 'N' },
};

static const u16 f3rp70_bus_sub_mdchntbl[32] = {
	('0' << 8) | '8', ('1' << 8) | '6', ('3' << 8) | '2', ('6' << 8) | '4',
	('0' << 8) | '2', ('0' << 8) | '4', ('0' << 8) | '8', ('1' << 8) | '6',
	('0' << 8) | '1', ('0' << 8) | '4', ('0' << 8) | '8', ('1' << 8) | '6',
	('0' << 8) | '0', ('0' << 8) | '0', ('0' << 8) | '0', ('0' << 8) | '0',
	('0' << 8) | '2', ('0' << 8) | '4', ('0' << 8) | '8', ('1' << 8) | '6',
	('0' << 8) | '1', ('0' << 8) | '3', ('0' << 8) | '5', ('0' << 8) | '7',
	('0' << 8) | '4', ('1' << 8) | '2', ('1' << 8) | '4', ('1' << 8) | '0',
	('0' << 8) | '1', ('0' << 8) | '2', ('0' << 8) | '4', ('0' << 8) | '8',
};

static const u16 f3rp70_bus_sub_dio_bits[4] = { 16U, 16U, 32U, 64U };

/*
 * Full 64-byte legacy F3IOMOD_T mirror used during subunit discovery and
 * add-on IOT sync so comparisons and writes preserve every field cleanly.
 */
struct f3rp70_bus_sub_mod {
	u8 unit;
	u8 slot;
	u16 cardid;
	u16 mdtyp1;
	u16 mdtyp2;
	u32 mdnm;
	u8 mlt;
	u8 rsv;
	u8 xnm;
	u8 ynm;
	u16 xoff;
	u16 yoff;
	u16 regnm;
	u16 regoff;
	u16 cnfnm;
	u16 cnfoff;
	u8 isnm;
	u8 imnm;
	u16 isoff;
	u16 imoff;
	u16 rsv1;
	u32 ioad;
	u32 ioed;
	u16 mdif0;
	u16 mdif1;
	u16 ref_bfs;
	u16 ref_bfe;
	u16 req_coms;
	u16 req_come;
	u16 res_coms;
	u16 res_come;
	u16 csa_st;
	u16 dmaflg;
};

struct f3rp70_bus_sub_iot {
	u8 slot;
	u8 bsno;
	u32 mdnm;
	u32 ioad;
	u32 ioed;
	u8 rsv;
	u8 mdid;
	u16 mdif;
	u16 flag;
};

static u32 f3rp70_bus_subunit_fixed_addr(unsigned int unit, unsigned int slot)
{
	return F3RP70_BUS_IOBUS_TOP +
	       (unit * F3RP70_BUS_SLOTS + (slot - 1U)) * F3RP70_BUS_SLOT_WINDOW;
}

static u32 f3rp70_bus_subunit_encode_logical(unsigned int unit,
					     unsigned int slot, u32 byte_addr)
{
	u32 logical = (unit << F3RP70_BUS_ADDR_UNIT_SHIFT) |
		      ((slot - 1U) << F3RP70_BUS_ADDR_SLOT_SHIFT) |
		      (byte_addr & F3RP70_BUS_ADDRESS_MASK);

	return f3rp70_bus_access_wordswap(logical);
}

static int f3rp70_bus_subunit_bic_rd8(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int bank, u32 encoded_addr,
				      unsigned int cmd, u8 *value)
{
	unsigned int stride = bank * F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      encoded_addr);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride, cmd);
	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_bank_error(ops, bank);
	*value = f3rp70_bus_access_bic_read8(ops, F3RP70_BUS_BIC_DATA + stride +
						  F3RP70_BUS_BIC_DATA_BYTE_LANE);
	return ret;
}

static int f3rp70_bus_subunit_bic_wr8(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int bank, u32 encoded_addr,
				      unsigned int cmd, u8 value)
{
	unsigned int stride = bank * F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      encoded_addr);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_DATA + stride +
					  F3RP70_BUS_BIC_DATA_BYTE_LANE, value);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride, cmd);
	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	return f3rp70_bus_access_bank_error(ops, bank);
}

static int f3rp70_bus_subunit_bic_rd16(const struct f3rp70_bus_mmio_ops *ops,
				       unsigned int bank, u32 encoded_addr,
				       unsigned int cmd, u16 *value)
{
	unsigned int stride = bank * F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      encoded_addr);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride, cmd);
	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	ret = f3rp70_bus_access_bank_error(ops, bank);
	*value = f3rp70_bus_access_bic_read16(ops, F3RP70_BUS_BIC_DATA + stride);
	return ret;
}

static int f3rp70_bus_subunit_bic_wr16(const struct f3rp70_bus_mmio_ops *ops,
				       unsigned int bank, u32 encoded_addr,
				       unsigned int cmd, u16 value)
{
	unsigned int stride = bank * F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      encoded_addr);
	f3rp70_bus_access_bic_write16(ops, F3RP70_BUS_BIC_DATA + stride, value);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride, cmd);
	ret = f3rp70_bus_access_bic_wait(ops, bank);
	if (ret)
		return ret;
	return f3rp70_bus_access_bank_error(ops, bank);
}

static int f3rp70_bus_subunit_mem_read16s(const struct f3rp70_bus_mmio_ops *ops,
					  u32 bus_addr, u16 *words,
					  unsigned int count)
{
	unsigned int i;
	int ret;

	for (i = 0; i < count; i++) {
		u32 enc = f3rp70_bus_access_wordswap(bus_addr + i * 2U);

		ret = f3rp70_bus_subunit_bic_rd16(ops, F3RP70_BUS_BIC_BANK_TASK,
						  enc, F3RP70_BUS_CMD_MEM_READ16,
						  &words[i]);
		if (ret)
			return ret;
	}
	return 0;
}

static int f3rp70_bus_subunit_ga_rd8(const struct f3rp70_bus_mmio_ops *ops,
				     u32 bus_addr, u8 *value)
{
	return f3rp70_bus_subunit_bic_rd8(ops, F3RP70_BUS_BIC_BANK_TASK,
					  f3rp70_bus_access_wordswap(bus_addr),
					  F3RP70_BUS_CMD_IO_READ8, value);
}

static int f3rp70_bus_subunit_ga_wr8(const struct f3rp70_bus_mmio_ops *ops,
				     u32 bus_addr, u8 value)
{
	return f3rp70_bus_subunit_bic_wr8(ops, F3RP70_BUS_BIC_BANK_TASK,
					  f3rp70_bus_access_wordswap(bus_addr),
					  F3RP70_BUS_CMD_IO_WRITE8, value);
}

static int f3rp70_bus_subunit_ga_rd16(const struct f3rp70_bus_mmio_ops *ops,
				      u32 bus_addr, u16 *value)
{
	return f3rp70_bus_subunit_bic_rd16(ops, F3RP70_BUS_BIC_BANK_TASK,
					   f3rp70_bus_access_wordswap(bus_addr),
					   F3RP70_BUS_CMD_IO_READ16, value);
}

static int f3rp70_bus_subunit_ga_wr16(const struct f3rp70_bus_mmio_ops *ops,
				      u32 bus_addr, u16 value)
{
	return f3rp70_bus_subunit_bic_wr16(ops, F3RP70_BUS_BIC_BANK_TASK,
					   f3rp70_bus_access_wordswap(bus_addr),
					   F3RP70_BUS_CMD_IO_WRITE16, value);
}

static void f3rp70_bus_subunit_read_mod(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int unit, unsigned int slot,
					struct f3rp70_bus_sub_mod *m)
{
	unsigned int off = f3rp70_bus_module_index(unit, slot) *
			   F3RP70_BUS_MOD_ENTRY_SIZE;
	void *ctx = ops->context;

	memset(m, 0, sizeof(*m));
	m->unit = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_UNIT);
	m->slot = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SLOT);
	m->cardid = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_CARDID);
	m->mdtyp1 = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_TYPE);
	m->mdtyp2 = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SUBTYPE);
	m->mdnm = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_NAME);
	m->mlt = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_PREPARED);
	m->rsv = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_PREPARED + 1U);
	m->xnm = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_INPUT_BYTES);
	m->ynm = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_OUTPUT_BYTES);
	m->xoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_INPUT_OFFSET);
	m->yoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_OUTPUT_OFFSET);
	m->regnm = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REGISTER_BYTES);
	m->regoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REGISTER_OFFSET);
	m->cnfnm = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MODE_BYTES);
	m->cnfoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MODE_OFFSET);
	m->isnm = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_STATUS_BYTES);
	m->imnm = ops->read8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_BYTES);
	m->isoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_STATUS_OFFSET);
	m->imoff = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_OFFSET);
	m->rsv1 = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_OFFSET + 2U);
	m->ioad = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_ADDRESS);
	m->ioed = ops->read32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_END);
	m->mdif0 = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MDIF0);
	m->mdif1 = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MDIF1);
	m->ref_bfs = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REF_BFS);
	m->ref_bfe = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REF_BFE);
	m->req_coms = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REQ_COMS);
	m->req_come = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REQ_COME);
	m->res_coms = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_RES_COMS);
	m->res_come = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_RES_COME);
	m->csa_st = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_CSA_ST);
	m->dmaflg = ops->read16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_DMAFLG);
}

static void f3rp70_bus_subunit_write_mod(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int unit, unsigned int slot,
					 const struct f3rp70_bus_sub_mod *m)
{
	unsigned int off = f3rp70_bus_module_index(unit, slot) *
			   F3RP70_BUS_MOD_ENTRY_SIZE;
	void *ctx = ops->context;

	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_UNIT, m->unit);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SLOT, m->slot);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_CARDID, m->cardid);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_TYPE, m->mdtyp1);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_SUBTYPE, m->mdtyp2);
	ops->write32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_NAME, m->mdnm);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_PREPARED, m->mlt);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_PREPARED + 1U, m->rsv);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_INPUT_BYTES, m->xnm);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_OUTPUT_BYTES, m->ynm);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_INPUT_OFFSET, m->xoff);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_OUTPUT_OFFSET, m->yoff);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REGISTER_BYTES, m->regnm);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REGISTER_OFFSET, m->regoff);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MODE_BYTES, m->cnfnm);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MODE_OFFSET, m->cnfoff);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_STATUS_BYTES, m->isnm);
	ops->write8(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_BYTES, m->imnm);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_STATUS_OFFSET, m->isoff);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_OFFSET, m->imoff);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MASK_OFFSET + 2U, m->rsv1);
	ops->write32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_ADDRESS, m->ioad);
	ops->write32(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_END, m->ioed);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MDIF0, m->mdif0);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_MDIF1, m->mdif1);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REF_BFS, m->ref_bfs);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REF_BFE, m->ref_bfe);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REQ_COMS, m->req_coms);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_REQ_COME, m->req_come);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_RES_COMS, m->res_coms);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_RES_COME, m->res_come);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_CSA_ST, m->csa_st);
	ops->write16(ctx, F3RP70_BUS_REG_MOD, off + F3RP70_BUS_MOD_DMAFLG, m->dmaflg);
}

static void f3rp70_bus_subunit_clear_mod(struct f3rp70_bus_sub_mod *m)
{
	u8 unit = m->unit;
	u8 slot = m->slot;

	memset(m, 0, sizeof(*m));
	m->unit = unit;
	m->slot = slot;
}

static void f3rp70_bus_subunit_write_iot(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int unit, unsigned int slot,
					 const struct f3rp70_bus_sub_iot *iot)
{
	unsigned int off = F3RP70_BUS_COM_IOT_BASE +
			   f3rp70_bus_module_index(unit, slot) *
			   F3RP70_BUS_IOT_ENTRY_SIZE;
	void *ctx = ops->context;

	ops->write8(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_SLOT, iot->slot);
	ops->write8(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_BSNO, iot->bsno);
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_MDNM,
		     (u16)(iot->mdnm & 0xffffU));
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_MDNM + 2U,
		     (u16)(iot->mdnm >> 16));
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_IOAD,
		     (u16)(iot->ioad & 0xffffU));
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_IOAD + 2U,
		     (u16)(iot->ioad >> 16));
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_IOED,
		     (u16)(iot->ioed & 0xffffU));
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_IOED + 2U,
		     (u16)(iot->ioed >> 16));
	ops->write8(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_RSV, iot->rsv);
	ops->write8(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_MDID, iot->mdid);
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_MDIF, iot->mdif);
	ops->write16(ctx, F3RP70_BUS_REG_COM, off + F3RP70_BUS_IOT_FLAG, iot->flag);
}

static void f3rp70_bus_subunit_decode_iot_words(const u16 words[10],
						struct f3rp70_bus_sub_iot *iot)
{
	iot->slot = (u8)(words[0] & 0xffU);
	iot->bsno = (u8)(words[0] >> 8);
	iot->mdnm = (u32)words[1] | ((u32)words[2] << 16);
	iot->ioad = (u32)words[3] | ((u32)words[4] << 16);
	iot->ioed = (u32)words[5] | ((u32)words[6] << 16);
	iot->rsv = (u8)(words[7] & 0xffU);
	iot->mdid = (u8)(words[7] >> 8);
	iot->mdif = words[8];
	iot->flag = words[9];
}

static int f3rp70_bus_subunit_inf_dio(const struct f3rp70_bus_mmio_ops *ops,
				      struct f3rp70_bus_sub_mod *m)
{
	unsigned int ch = (m->mdif0 & F3RP70_BUS_MDIF0_CH_MASK) >>
			  F3RP70_BUS_MDIF0_CH_SHIFT;
	u8 asic = 0;
	int ret;

	ret = f3rp70_bus_subunit_ga_rd8(ops, m->ioad + F3RP70_BUS_IOGA_ASICTYP,
					&asic);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;

	m->mdtyp1 = asic ? F3RP70_BUS_SUB_TYP_NDIO : F3RP70_BUS_SUB_TYP_DIO;
	m->mdtyp2 = ((m->mdif0 & F3RP70_BUS_MDIF0_OU_CARD) ? F3RP70_BUS_SUB_TYP_OUT : 0U) |
		    ((m->mdif0 & F3RP70_BUS_MDIF0_IN_CARD) ? F3RP70_BUS_SUB_TYP_IN : 0U);
	if (m->mdif0 & F3RP70_BUS_MDIF0_IR_CARD)
		m->mdtyp2 |= F3RP70_BUS_SUB_TYP_INTR;

	if (m->mdtyp2 & F3RP70_BUS_SUB_TYP_IN) {
		m->xoff = F3RP70_BUS_DIO_X_REL_OFF;
		m->xnm = (u8)(f3rp70_bus_sub_dio_bits[ch] >> 3);
	}
	if (m->mdtyp2 & F3RP70_BUS_SUB_TYP_OUT) {
		m->yoff = F3RP70_BUS_DIO_Y_REL_OFF;
		m->ynm = (u8)(f3rp70_bus_sub_dio_bits[ch] >> 2);
	}
	if (m->mdif0 & F3RP70_BUS_MDIF0_M_FLAG) {
		m->cnfoff = F3RP70_BUS_DIO_MODE_OFF;
		m->cnfnm = F3RP70_BUS_DIO_MODE_BYTES;
	}
	if (m->mdtyp2 & F3RP70_BUS_SUB_TYP_INTR) {
		m->isoff = F3RP70_BUS_DIO_INT_STATUS_OFF;
		m->isnm = m->xnm;
		m->imoff = F3RP70_BUS_DIO_INT_MASK_OFF;
		m->imnm = m->xnm;
	}
	return 0;
}

static void f3rp70_bus_subunit_inf_sreg(struct f3rp70_bus_sub_mod *m)
{
	unsigned int sc = ((m->mdif0 & F3RP70_BUS_MDIF0_S_FLAG) ? 2U : 0U) |
			  ((m->mdif0 & F3RP70_BUS_MDIF0_CT_FLAG) ? 1U : 0U);
	static const u16 styp[4][4] = {
		{ 0U, 0U, 0U, 0U },
		{ F3RP70_BUS_SUB_TYP_OUT, 32U, 0U, F3RP70_BUS_SREG_Y_REL_OFF },
		{ F3RP70_BUS_SUB_TYP_IN, 32U << 8, F3RP70_BUS_SREG_X_REL_OFF, 0U },
		{ F3RP70_BUS_SUB_TYP_IO, (32U << 8) | 32U,
		  F3RP70_BUS_SREG_X_REL_OFF, F3RP70_BUS_SREG_Y_REL_OFF },
	};

	m->mdtyp1 = F3RP70_BUS_SUB_TYP_SREG;
	m->mdtyp2 = styp[sc][0];
	m->xnm = (u8)(((styp[sc][1] >> 8) & 0xffU) >> 3);
	m->xoff = styp[sc][2];
	m->ynm = (u8)((styp[sc][1] & 0xffU) >> 2);
	m->yoff = styp[sc][3];
	m->regoff = F3RP70_BUS_SREG_DATA_OFF;
	m->regnm = F3RP70_BUS_SREG_DATA_BYTES;

	if (m->mdif0 & F3RP70_BUS_MDIF0_M_FLAG) {
		m->cnfoff = F3RP70_BUS_SREG_MODE_OFF;
		m->cnfnm = F3RP70_BUS_SREG_MODE_BYTES;
	}
	if (m->mdif0 & F3RP70_BUS_MDIF0_IR_CARD) {
		m->mdtyp2 |= F3RP70_BUS_SUB_TYP_INTR;
		m->isoff = F3RP70_BUS_SREG_INT_STATUS_OFF;
		m->isnm = 2U;
		m->imoff = F3RP70_BUS_SREG_INT_MASK_OFF;
		m->imnm = 2U;
	}
}

static int f3rp70_bus_subunit_inf_mod(const struct f3rp70_bus_mmio_ops *ops,
				      struct f3rp70_bus_sub_mod *m)
{
	unsigned int dtype = (m->mdif0 & F3RP70_BUS_MDIF0_D_TYPE_MASK) >>
			     F3RP70_BUS_MDIF0_D_TYPE_SHIFT;
	int ret;

	if (m->cardid == F3RP70_BUS_SUB_LR_MOD_ID) {
		m->mdtyp1 = F3RP70_BUS_MOD_TYPE_EXTR;
	} else if (!(m->mdif0 & F3RP70_BUS_MDIF0_C_FLAG) && !dtype) {
		ret = f3rp70_bus_subunit_inf_dio(ops, m);
		if (ret)
			return ret;
	} else if (!(m->mdif0 & F3RP70_BUS_MDIF0_C_FLAG)) {
		f3rp70_bus_subunit_inf_sreg(m);
	} else {
		m->mdtyp1 = F3RP70_BUS_SUB_TYP_CMND;
	}

	if (m->mdif0 & F3RP70_BUS_MDIF0_IR_CARD)
		m->mdtyp2 |= F3RP70_BUS_SUB_TYP_INTR;
	return 0;
}

static int f3rp70_bus_subunit_inf_lreg(const struct f3rp70_bus_mmio_ops *ops,
				       struct f3rp70_bus_sub_mod *m)
{
	u16 lreg[F3RP70_BUS_LREG_WORDS];
	u16 in_adr, in_siz, out_adr, out_siz, md_adr, md_siz;
	u32 tmp_adr, tmp_end;
	int ret;

	m->mdtyp1 = F3RP70_BUS_SUB_TYP_LREG;

	ret = f3rp70_bus_subunit_mem_read16s(ops, m->ioad, lreg,
					     F3RP70_BUS_LREG_WORDS);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;

	if (m->mdif1 != F3RP70_BUS_SUB_BAD_MDIF1) {
		if (m->mdif1 & F3RP70_BUS_MDIF1_LINK_BURST)
			m->mdtyp1 |= F3RP70_BUS_SUB_TYP_LBST;
		if (m->mdif1 & F3RP70_BUS_MDIF1_EC_FLAG)
			m->mdtyp1 |= F3RP70_BUS_SUB_TYP_ECMND;
		if (m->mdif1 & F3RP70_BUS_MDIF1_ELINK)
			m->mdtyp1 |= F3RP70_BUS_SUB_TYP_ELNK;
	}

	if (m->mdif0 & (F3RP70_BUS_MDIF0_S_FLAG | F3RP70_BUS_MDIF0_CT_FLAG)) {
		if (lreg[9]) {
			m->xoff = lreg[8];
			m->xnm = (u8)lreg[9];
			m->mdtyp2 |= F3RP70_BUS_SUB_TYP_IN;
		}
		if (lreg[11]) {
			m->yoff = lreg[10];
			m->ynm = (u8)lreg[11];
			m->mdtyp2 |= F3RP70_BUS_SUB_TYP_OUT;
		}
	}

	in_adr = lreg[12];
	in_siz = lreg[13];
	out_adr = lreg[14];
	out_siz = lreg[15];
	md_adr = lreg[16];
	md_siz = lreg[17];

	{
		bool have_reg = false;

		tmp_adr = 0U;
		tmp_end = 0U;
		if (in_siz) {
			tmp_adr = in_adr;
			tmp_end = (u32)in_adr + in_siz;
			have_reg = true;
		}
		if (out_siz) {
			if (!have_reg || out_adr < tmp_adr)
				tmp_adr = out_adr;
			if (!have_reg || (u32)out_adr + out_siz > tmp_end)
				tmp_end = (u32)out_adr + out_siz;
			have_reg = true;
		}
		if (md_siz) {
			if (!have_reg || md_adr < tmp_adr)
				tmp_adr = md_adr;
			if (!have_reg || (u32)md_adr + md_siz > tmp_end)
				tmp_end = (u32)md_adr + md_siz;
			have_reg = true;
		}

		m->regoff = have_reg ? (u16)tmp_adr : 0U;
		m->regnm = (have_reg && tmp_end >= tmp_adr) ?
			   (u16)(tmp_end - tmp_adr) : 0U;
	}

	if (m->mdif0 & F3RP70_BUS_MDIF0_M_FLAG) {
		m->cnfoff = md_adr;
		m->cnfnm = md_siz;
	}
	if (m->mdif0 & F3RP70_BUS_MDIF0_IR_CARD) {
		m->mdtyp2 |= F3RP70_BUS_SUB_TYP_INTR;
		m->isoff = lreg[20];
		m->isnm = (u8)lreg[21];
		m->imoff = lreg[18];
		m->imnm = (u8)lreg[19];
	}
	return 0;
}

static int f3rp70_bus_subunit_inf_maf(const struct f3rp70_bus_mmio_ops *ops,
				      struct f3rp70_bus_sub_mod *m)
{
	int ret;

	if (!(m->mdif0 & F3RP70_BUS_MDIF0_C_FLAG)) {
		ret = f3rp70_bus_subunit_inf_lreg(ops, m);
		if (ret)
			return ret;
	} else {
		m->mdtyp1 = F3RP70_BUS_SUB_TYP_CMND;
	}

	if (m->mdif0 & F3RP70_BUS_MDIF0_IR_CARD)
		m->mdtyp2 |= F3RP70_BUS_SUB_TYP_INTR;
	if (m->mdif0 & F3RP70_BUS_MDIF0_LINK)
		m->mdtyp1 |= F3RP70_BUS_SUB_TYP_LNK;
	if (m->mdif0 & F3RP70_BUS_MDIF0_PC_LINK)
		m->mdtyp1 |= F3RP70_BUS_SUB_TYP_PLNK;

	if (m->mdtyp1 & F3RP70_BUS_SUB_TYP_PLNK) {
		u16 lnk_inf = 0;
		u16 plnk[F3RP70_BUS_SUB_PLNK_WORDS];

		ret = f3rp70_bus_subunit_mem_read16s(ops,
						     m->ioad +
						     F3RP70_BUS_LREG_LNK_INF_OFF,
						     &lnk_inf, 1U);
		if (ret)
			return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
		if ((lnk_inf & 1U) || m->ioed < m->ioad ||
		    (u32)lnk_inf + F3RP70_BUS_SUB_PLNK_WORDS * 2U - 1U >
		    m->ioed - m->ioad)
			return -EIO;
		ret = f3rp70_bus_subunit_mem_read16s(ops, m->ioad + lnk_inf,
						     plnk,
						     F3RP70_BUS_SUB_PLNK_WORDS);
		if (ret)
			return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
		m->ref_bfs = plnk[0];
		m->ref_bfe = plnk[1];
		m->req_coms = plnk[2];
		m->req_come = plnk[3];
		m->res_coms = plnk[4];
		m->res_come = plnk[5];
	}
	return 0;
}

static int f3rp70_bus_subunit_read_card_id(const struct f3rp70_bus_mmio_ops *ops,
					   unsigned int unit,
					   unsigned int slot, u8 *cardid,
					   u16 cardinf[2])
{
	u32 fixed_addr = f3rp70_bus_subunit_fixed_addr(unit, slot);
	u32 info_addr = fixed_addr;
	u8 scadst = 0;
	u16 cadsad = 0, modfc1 = 0;
	u16 iocinf[2] = { 0, 0 };
	int ret;

	*cardid = 0U;
	cardinf[0] = 0U;
	cardinf[1] = 0U;

	ret = f3rp70_bus_subunit_ga_rd8(ops,
					fixed_addr + F3RP70_BUS_IOGA_SCADST,
					&scadst);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;
	ret = f3rp70_bus_subunit_ga_wr8(ops,
					fixed_addr + F3RP70_BUS_IOGA_SCADST,
					scadst);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;
	if (scadst & F3RP70_BUS_SUB_SCADST_BUSY)
		return 0;

	ret = f3rp70_bus_subunit_ga_rd16(ops,
					 fixed_addr + F3RP70_BUS_IOGA_CADSAD,
					 &cadsad);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;

	/* MODULE_KEEP: follow already-remapped MAF address when MODFC1 bit 4 is set. */
	ret = f3rp70_bus_subunit_ga_rd16(ops,
					 fixed_addr + F3RP70_BUS_IOGA_MODFC1,
					 &modfc1);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;
	if (modfc1 & F3RP70_BUS_SUB_MODFC1_REMAP)
		info_addr = F3RP70_BUS_IOBUS_TOP + (((u32)modfc1 >> 5) << 7);

	ret = f3rp70_bus_subunit_mem_read16s(ops, info_addr, iocinf, 2U);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;

	*cardid = (u8)(cadsad & 0x00ffU);
	cardinf[0] = iocinf[0];
	cardinf[1] = iocinf[1];
	return 0;
}

static int f3rp70_bus_subunit_unmap_maf(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int unit, unsigned int slot)
{
	u32 fixed_addr = f3rp70_bus_subunit_fixed_addr(unit, slot);

	return f3rp70_bus_subunit_ga_wr16(ops,
					  fixed_addr + F3RP70_BUS_IOGA_MODFC1,
					  0U);
}

static int f3rp70_bus_subunit_cnfg_modify(const struct f3rp70_bus_mmio_ops *ops,
					  struct f3rp70_bus_sub_mod *m,
					  const struct f3rp70_bus_sub_mod *old,
					  const struct f3rp70_bus_subunit_maf_slot *cached,
					  u32 ioalmt, u32 *md_top,
					  bool *reused_out)
{
	u32 fixed_addr = f3rp70_bus_subunit_fixed_addr(m->unit, m->slot);
	unsigned int io_siz = (m->mdif1 & F3RP70_BUS_MDIF1_IO_SIZ_MASK) >>
			      F3RP70_BUS_MDIF1_IO_SIZ_SHIFT;
	u32 win_size = F3RP70_BUS_SUB_MIN_MAF_WINDOW << io_siz;
	u32 io_top, io_end, name = 0, reuse_ioad = 0;
	u16 modfc1 = 0, name_w[2] = { 0, 0 }, modify, bank = 0;
	bool reused = false;
	int ret;

	*reused_out = false;
	ret = f3rp70_bus_subunit_ga_rd16(ops,
					 fixed_addr + F3RP70_BUS_IOGA_MODFC1,
					 &modfc1);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
	if (modfc1 & F3RP70_BUS_SUB_MODFC1_REMAP) {
		u32 src = old->ioad ? old->ioad :
			  (F3RP70_BUS_IOBUS_TOP + (((u32)modfc1 >> 5) << 7));

		ret = f3rp70_bus_subunit_mem_read16s(ops,
						     src + F3RP70_BUS_LREG_ID_OFF,
						     name_w, 2U);
		if (ret)
			return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
	} else {
		ret = f3rp70_bus_subunit_mem_read16s(ops,
						     fixed_addr +
						     F3RP70_BUS_LREG_ID_OFF,
						     name_w, 2U);
		if (ret)
			return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
	}
	name = (u32)name_w[0] | ((u32)name_w[1] << 16);
	if (name != 0U && name == old->mdnm && old->ioad != 0U &&
	    old->ioed >= old->ioad && (old->ioed - old->ioad + 1U) == win_size) {
		reuse_ioad = old->ioad;
		reused = true;
	} else if (cached && name != 0U && name == cached->mdnm &&
		   cached->ioad != 0U && cached->win_size == win_size) {
		reuse_ioad = cached->ioad;
		reused = true;
	}

	io_top = reused ? reuse_ioad : *md_top;
	if (io_top & (win_size - 1U)) {
		u32 aligned = io_top & ~(win_size - 1U);

		if (aligned > 0xffffffffU - win_size) {
			ops->write32(ops->context, F3RP70_BUS_REG_SYS,
				     F3RP70_BUS_SYS_INIERR, 1U);
			return -ENOSPC;
		}
		io_top = aligned + win_size;
	}
	if (io_top < F3RP70_BUS_IOBUS_TOP || io_top > ioalmt ||
	    win_size - 1U > ioalmt - io_top) {
		ops->write32(ops->context, F3RP70_BUS_REG_SYS,
			     F3RP70_BUS_SYS_INIERR, 1U);
		return -ENOSPC;
	}
	io_end = io_top + win_size - 1U;

	modify = (u16)((((io_top >> 2) & 0xffe0U) | 0x0017U) - io_siz);
	ret = f3rp70_bus_subunit_ga_wr16(ops,
					 fixed_addr + F3RP70_BUS_IOGA_MODFC1,
					 modify);
	if (ret)
		return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;

	m->ioad = io_top;
	m->ioed = io_end;
	m->mdnm = name;

	ret = f3rp70_bus_subunit_ga_wr8(ops,
					fixed_addr + F3RP70_BUS_IOGA_SCADST,
					F3RP70_BUS_SUB_SCADST_DONE);
	if (ret)
		goto err_unmap;

	/* RS22/41 (command-only without link/PC-link) skips LWADR setup. */
	if (!(m->mdif0 & F3RP70_BUS_MDIF0_LINK) &&
	    !(m->mdif0 & F3RP70_BUS_MDIF0_PC_LINK) &&
	    (m->mdif0 & F3RP70_BUS_MDIF0_C_FLAG)) {
		*reused_out = reused;
		if (!reused)
			*md_top = io_end + 1U;
		return 0;
	}

	if (!(m->cardid & F3RP70_BUS_SUB_CARD_NO_BANK_BIT)) {
		ret = f3rp70_bus_subunit_mem_read16s(ops,
						     io_top +
						     F3RP70_BUS_LREG_BANK_OFF,
						     &bank, 1U);
		if (ret)
			goto err_unmap;
	}
	bank = (u16)((((bank >> 2) & 0xffe0U) | 0x0017U) - io_siz);
	ret = f3rp70_bus_subunit_ga_wr16(ops,
					 fixed_addr + F3RP70_BUS_IOGA_LWADR,
					 bank);
	if (ret)
		goto err_unmap;

	/* Advance allocation pointer only after all IOGA registers succeeded. */
	*reused_out = reused;
	if (!reused)
		*md_top = io_end + 1U;
	return 0;

err_unmap: {
		int unmap_ret = f3rp70_bus_subunit_unmap_maf(ops, m->unit,
							     m->slot);

		if (unmap_ret && !reused)
			*md_top = io_end + 1U;
		if (ret == -ETIMEDOUT || unmap_ret == -ETIMEDOUT)
			return -ETIMEDOUT;
		return -EIO;
	}
}

static int f3rp70_bus_subunit_cnfg_io(const struct f3rp70_bus_mmio_ops *ops,
				      struct f3rp70_bus_sub_mod *m)
{
	u32 fixed_addr = f3rp70_bus_subunit_fixed_addr(m->unit, m->slot);
	u32 name = 0;
	int ret;

	if (m->cardid == F3RP70_BUS_SUB_LR_MOD_ID) {
		u16 subcode = 0;

		ret = f3rp70_bus_subunit_mem_read16s(ops,
						     fixed_addr +
						     F3RP70_BUS_LR_STATUS_OFFSET,
						     &subcode, 1U);
		if (ret)
			return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
		switch (subcode & 0x0f00U) {
		case F3RP70_BUS_SUB_LR20_SUBID:
			name = F3RP70_BUS_SUB_LR20_NAME;
			break;
		case F3RP70_BUS_SUB_LR01_SUBID:
			name = F3RP70_BUS_SUB_LR01_NAME;
			break;
		case F3RP70_BUS_SUB_LR02_SUBID:
			name = F3RP70_BUS_SUB_LR02_NAME;
			break;
		default:
			return -EINVAL;
		}
		m->mdif0 = 0U;
	} else if (((m->cardid >> 8) & 0x7fU) == F3RP70_BUS_SUB_LU01_ID &&
		   !(m->mdif0 & F3RP70_BUS_MDIF0_ID_FLAG)) {
		name = F3RP70_BUS_SUB_LU01_NAME;
	} else {
		u8 id_byte = (u8)((m->cardid >> 8) & 0x7fU);
		unsigned int dtype = (m->mdif0 & F3RP70_BUS_MDIF0_D_TYPE_MASK) >>
				     F3RP70_BUS_MDIF0_D_TYPE_SHIFT;
		unsigned int ch = (m->mdif0 & F3RP70_BUS_MDIF0_CH_MASK) >>
				  F3RP70_BUS_MDIF0_CH_SHIFT;
		unsigned int i;

		if (id_byte == F3RP70_BUS_SUB_XH_ID)
			dtype = F3RP70_BUS_SUB_DTYPE_DIO2;
		else if (id_byte == F3RP70_BUS_SUB_YD14_ID)
			dtype = F3RP70_BUS_SUB_DTYPE_DIO3;
		else if (id_byte == F3RP70_BUS_SUB_XP01_ID)
			dtype = F3RP70_BUS_SUB_DTYPE_C32_2;

		if (m->mdif0 & F3RP70_BUS_MDIF0_ID_FLAG) {
			u16 id_w[2] = { 0, 0 };

			ret = f3rp70_bus_subunit_mem_read16s(ops,
							     fixed_addr +
							     F3RP70_BUS_DIO_ID_OFF,
							     id_w, 2U);
			if (ret)
				return ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO;
			name = ((u32)id_w[0] << 16) | (u32)id_w[1];
		} else {
			for (i = 0; i < sizeof(f3rp70_bus_sub_ioidtbl) /
					sizeof(f3rp70_bus_sub_ioidtbl[0]);
			     i++) {
				if (id_byte == f3rp70_bus_sub_ioidtbl[i].id) {
					name = ((u32)f3rp70_bus_sub_ioidtbl[i].name << 16) |
					       f3rp70_bus_sub_mdchntbl[dtype * 4U + ch];
					break;
				}
			}
		}

		if (dtype == F3RP70_BUS_SUB_DTYPE_DIO2 ||
		    dtype == F3RP70_BUS_SUB_DTYPE_DIO3)
			m->mdif0 = (u16)((m->mdif0 & ~F3RP70_BUS_MDIF0_CH_MASK) |
					 (1U << F3RP70_BUS_MDIF0_CH_SHIFT));

		if (id_byte == F3RP70_BUS_SUB_XP02_ID ||
		    id_byte == F3RP70_BUS_SUB_XP01_ID)
			m->mdif0 |= F3RP70_BUS_MDIF0_CT_FLAG |
				    F3RP70_BUS_MDIF0_S_FLAG;

		if ((m->mdif0 & F3RP70_BUS_SUB_WD_RELAY_MASK) ==
		    F3RP70_BUS_SUB_WD_RELAY_MASK) {
			unsigned int cur_ch =
				(m->mdif0 & F3RP70_BUS_MDIF0_CH_MASK) >>
				F3RP70_BUS_MDIF0_CH_SHIFT;

			if (cur_ch >= 1U && cur_ch <= 3U)
				m->mdif0 = (u16)((m->mdif0 &
						  ~F3RP70_BUS_MDIF0_CH_MASK) |
						 ((cur_ch - 1U) <<
						  F3RP70_BUS_MDIF0_CH_SHIFT));
		}
	}

	m->ioad = fixed_addr;
	m->ioed = fixed_addr + F3RP70_BUS_SLOT_WINDOW - 1U;
	m->mdnm = f3rp70_bus_access_wordswap(name);
	return 0;
}

int f3rp70_bus_subunit_lr_dummy_read(const struct f3rp70_bus_mmio_ops *ops)
{
	unsigned int slot;

	if (!ops)
		return -EINVAL;

	for (slot = 1U; slot <= F3RP70_BUS_SLOTS; slot++) {
		struct f3rp70_bus_module_info mod;
		u16 dummy = 0;
		u32 enc;

		if (f3rp70_bus_access_read_module(ops, 0U, slot, &mod))
			continue;
		if (mod.type != F3RP70_BUS_MOD_TYPE_EXTR)
			continue;

		enc = f3rp70_bus_access_wordswap(mod.address +
						 F3RP70_BUS_LR_STATUS_OFFSET);
		(void)f3rp70_bus_subunit_bic_rd16(ops, F3RP70_BUS_BIC_BANK_ISR,
						  enc, F3RP70_BUS_CMD_MEM_READ16,
						  &dummy);
	}
	return 0;
}

int f3rp70_bus_subunit_probe_stray_lr(const struct f3rp70_bus_mmio_ops *ops,
				      unsigned int self_slot,
				      unsigned int *unit_mask_out)
{
	u16 irq_mask;
	unsigned int unit, slot, found_mask = 0U;
	bool any_cleared = false;

	if (!ops || !unit_mask_out || self_slot < 1U ||
	    self_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	*unit_mask_out = 0U;
	if (self_slot != F3RP70_BUS_PRIMARY_CPUNO)
		return 0;

	irq_mask = f3rp70_bus_irq_source_mask(self_slot);

	/*
	 * Scan all units 0..7 at their fixed IOGA slot windows (legacy
	 * searchIoInterrupt). Only LR cards (CADSAD low byte == 0x02) are
	 * cleared here so non-LR stray slots remain visible to m3io's
	 * silence_stray() + storm limiter. Unit 0 is included so parent
	 * TYP_EXTR (e.g. U0S05 F3LR01-0N) interrupts are always cleared.
	 * Bank 0 error bit 0x10 (MOD_FAILURE) is tolerated while a freshly
	 * powered subunit LR asserts its detection interrupt, whereas a BIC
	 * BUSY timeout (-ETIMEDOUT) aborts immediately.
	 */
	for (unit = 0U; unit < F3RP70_BUS_UNITS; unit++) {
		for (slot = 1U; slot <= F3RP70_BUS_SLOTS; slot++) {
			u32 base = (unit * F3RP70_BUS_SLOTS + (slot - 1U)) *
				   F3RP70_BUS_SLOT_WINDOW;
			u32 enc_sts = f3rp70_bus_subunit_encode_logical(unit, slot,
									base +
									F3RP70_BUS_IOGA_SLIRQC);
			u32 enc_clr = f3rp70_bus_subunit_encode_logical(unit, slot,
									base +
									F3RP70_BUS_IOGA_SLIRQF);
			u32 enc_id = f3rp70_bus_subunit_encode_logical(unit, slot,
								       base +
								       F3RP70_BUS_IOGA_CADSAD);
			u16 sts = 0, cadsad = 0;
			int err;

			err = f3rp70_bus_subunit_bic_rd16(ops,
							  F3RP70_BUS_BIC_BANK_ISR,
							  enc_sts,
							  F3RP70_BUS_CMD_IO_READ16,
							  &sts);
			if (err == -ETIMEDOUT)
				return -ETIMEDOUT;
			if (err < 0 || (err & ~F3RP70_BUS_SUB_ISR_FAIL_MASK))
				continue;
			if ((sts & irq_mask) != irq_mask)
				continue;

			err = f3rp70_bus_subunit_bic_rd16(ops,
							  F3RP70_BUS_BIC_BANK_ISR,
							  enc_id,
							  F3RP70_BUS_CMD_IO_READ16,
							  &cadsad);
			if (err == -ETIMEDOUT)
				return -ETIMEDOUT;
			if (err < 0 || (err & ~F3RP70_BUS_SUB_ISR_FAIL_MASK))
				continue;
			if ((cadsad & 0x00ffU) != F3RP70_BUS_LR_CARD_ID)
				continue;

			err = f3rp70_bus_subunit_bic_wr8(ops,
							 F3RP70_BUS_BIC_BANK_ISR,
							 enc_clr,
							 F3RP70_BUS_CMD_IO_WRITE8,
							 0U);
			if (err == -ETIMEDOUT)
				return -ETIMEDOUT;
			if (err < 0 || (err & ~F3RP70_BUS_SUB_ISR_FAIL_MASK))
				continue;
			any_cleared = true;
			if (unit >= 1U)
				found_mask |= 1U << unit;
		}
	}

	*unit_mask_out = found_mask;
	return (found_mask || any_cleared) ? 1 : 0;
}

static int f3rp70_bus_subunit_scan_maf_slot(const struct f3rp70_bus_mmio_ops *ops,
					    struct f3rp70_bus_sub_mod *new_mod,
					    const struct f3rp70_bus_sub_mod *old_mod,
					    struct f3rp70_bus_subunit_maf_slot *cached,
					    u32 ioalmt, u32 *slave_a)
{
	u32 next_slave_a = *slave_a;
	bool reused = false;
	int ret;

	ret = f3rp70_bus_subunit_cnfg_modify(ops, new_mod, old_mod, cached,
					     ioalmt, &next_slave_a, &reused);
	if (ret) {
		/*
		 * If MODFC1 unmap failed inside cnfg_modify, next_slave_a was
		 * advanced to isolate the stuck window.
		 */
		*slave_a = next_slave_a;
		if (ret == -ETIMEDOUT)
			return -ETIMEDOUT;
		f3rp70_bus_subunit_clear_mod(new_mod);
		return 0;
	}

	ret = f3rp70_bus_subunit_inf_maf(ops, new_mod);
	if (ret) {
		int unmap_ret = f3rp70_bus_subunit_unmap_maf(ops,
							     new_mod->unit,
							     new_mod->slot);

		if (unmap_ret && !reused)
			*slave_a = next_slave_a;
		if (ret == -ETIMEDOUT || unmap_ret == -ETIMEDOUT)
			return -ETIMEDOUT;
		f3rp70_bus_subunit_clear_mod(new_mod);
		return 0;
	}

	*slave_a = next_slave_a;
	if (cached) {
		cached->mdnm = new_mod->mdnm;
		cached->ioad = new_mod->ioad;
		cached->win_size = new_mod->ioed - new_mod->ioad + 1U;
	}
	return 0;
}

int f3rp70_bus_subunit_scan_unit(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int unit,
				 struct f3rp70_bus_subunit_maf_cache *cache,
				 bool *changed)
{
	u32 orig_slave_a, slave_a, ioalmt, cpumlt;
	unsigned int slot;
	bool any_changed = false;

	if (!ops || !changed || unit < 1U || unit >= F3RP70_BUS_UNITS)
		return -EINVAL;

	*changed = false;
	slave_a = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
			      F3RP70_BUS_SYS_IOADPT);
	orig_slave_a = slave_a;
	ioalmt = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
			     F3RP70_BUS_SYS_IOALMT);
	cpumlt = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
			     F3RP70_BUS_SYS_CPUMLT);

	for (slot = 1U; slot <= F3RP70_BUS_SLOTS; slot++) {
		struct f3rp70_bus_sub_mod old_mod, cmp_old, new_mod;
		u8 cardid = 0;
		u16 cardinf[2] = { 0, 0 };
		int ret;

		f3rp70_bus_subunit_read_mod(ops, unit, slot, &old_mod);
		/*
		 * Seed MAF history from boot-populated MOD entries before they
		 * might be cleared by an offline scan so power-back reclaims
		 * the original window.
		 */
		if (cache && !cache->slots[unit][slot - 1U].ioad &&
		    (old_mod.cardid & F3RP70_BUS_SUB_CARD_MAF_BIT) &&
		    old_mod.mdnm && old_mod.ioad &&
		    old_mod.ioed >= old_mod.ioad) {
			struct f3rp70_bus_subunit_maf_slot *c =
				&cache->slots[unit][slot - 1U];

			c->mdnm = old_mod.mdnm;
			c->ioad = old_mod.ioad;
			c->win_size = old_mod.ioed - old_mod.ioad + 1U;
		}
		memset(&new_mod, 0, sizeof(new_mod));
		new_mod.unit = (u8)unit;
		new_mod.slot = (u8)slot;

		ret = f3rp70_bus_subunit_read_card_id(ops, unit, slot, &cardid,
						      cardinf);
		if (ret == -ETIMEDOUT)
			goto err_timeout;
		new_mod.cardid = (u16)((u16)cardid << 8);
		new_mod.mdif0 = cardinf[0];
		new_mod.mdif1 = cardinf[1];

		if (cardid != 0U) {
			bool ok = true;

			/*
			 * Mirror 4.14 CuCheckModule IOBFEN setup on multi-CPU,
			 * but leave mlt (prepared) = 0 so f3rp70-m3io runs its
			 * full MSTRNO + IOBFEN prepare on first access.
			 */
			if (cpumlt >= 2U) {
				u32 fixed_addr =
					f3rp70_bus_subunit_fixed_addr(unit, slot);

				ret = f3rp70_bus_subunit_ga_wr8(ops,
								fixed_addr +
								F3RP70_BUS_IOGA_IOBFEN,
								F3RP70_BUS_SUB_IOBFEN_MULTI);
				if (ret == -ETIMEDOUT)
					goto err_timeout;
				if (ret) {
					f3rp70_bus_subunit_clear_mod(&new_mod);
					ok = false;
				}
			}

			if (ok && (new_mod.cardid & F3RP70_BUS_SUB_CARD_MAF_BIT)) {
				struct f3rp70_bus_subunit_maf_slot *cached =
					cache ? &cache->slots[unit][slot - 1U] :
						NULL;

				ret = f3rp70_bus_subunit_scan_maf_slot(ops,
								       &new_mod,
								       &old_mod,
								       cached,
								       ioalmt,
								       &slave_a);
				if (ret == -ETIMEDOUT)
					goto err_timeout;
			} else if (ok && new_mod.cardid != 0U) {
				ret = f3rp70_bus_subunit_cnfg_io(ops, &new_mod);
				if (!ret)
					ret = f3rp70_bus_subunit_inf_mod(ops,
									 &new_mod);
				if (ret == -ETIMEDOUT)
					goto err_timeout;
				if (ret)
					f3rp70_bus_subunit_clear_mod(&new_mod);
			}
		}

		/* Compare ignoring prepared (mlt) so rescans remain idempotent. */
		cmp_old = old_mod;
		cmp_old.mlt = 0U;
		if (memcmp(&new_mod, &cmp_old, sizeof(new_mod)) != 0) {
			struct f3rp70_bus_sub_iot iot;

			f3rp70_bus_subunit_write_mod(ops, unit, slot, &new_mod);
			memset(&iot, 0, sizeof(iot));
			iot.slot = (u8)slot;
			iot.bsno = (u8)unit;
			iot.mdnm = new_mod.mdnm;
			if (new_mod.cardid) {
				iot.ioad = f3rp70_bus_access_wordswap(new_mod.ioad |
								      F3RP70_BUS_IOBUS_TOP);
				iot.ioed = f3rp70_bus_access_wordswap(new_mod.ioed |
								      F3RP70_BUS_IOBUS_TOP);
			}
			iot.mdid = (u8)(new_mod.cardid >> 8);
			iot.mdif = new_mod.mdif0;
			f3rp70_bus_subunit_write_iot(ops, unit, slot, &iot);
			any_changed = true;
		} else if (new_mod.cardid != 0U && old_mod.mlt != 0U) {
			/*
			 * Clear MOD.prepared even when topology is unchanged so
			 * a power-cycled subunit re-runs MSTRNO/IOBFEN prepare
			 * in f3rp70-m3io without bumping iot_gen.
			 */
			unsigned int off = f3rp70_bus_module_index(unit, slot) *
					   F3RP70_BUS_MOD_ENTRY_SIZE +
					   F3RP70_BUS_MOD_PREPARED;

			ops->write8(ops->context, F3RP70_BUS_REG_MOD, off, 0U);
		}
	}

	ops->write32(ops->context, F3RP70_BUS_REG_SYS,
		     F3RP70_BUS_SYS_IOADPT, slave_a);
	*changed = any_changed;
	return 0;

err_timeout:
	if (any_changed || slave_a != orig_slave_a)
		ops->write32(ops->context, F3RP70_BUS_REG_SYS,
			     F3RP70_BUS_SYS_IOADPT, slave_a);
	*changed = any_changed;
	return -ETIMEDOUT;
}

static void f3rp70_bus_subunit_iot_to_mod(const struct f3rp70_bus_mmio_ops *ops,
					  unsigned int unit,
					  const u16 *iot_words)
{
	u32 slave_a = ops->read32(ops->context, F3RP70_BUS_REG_SYS,
				  F3RP70_BUS_SYS_IOADPT);
	unsigned int i;

	for (i = 0; i < F3RP70_BUS_SLOTS; i++) {
		unsigned int slot = i + 1U;
		struct f3rp70_bus_sub_iot iot;
		struct f3rp70_bus_sub_mod m;
		u16 mdif1 = 0;

		f3rp70_bus_subunit_decode_iot_words(&iot_words[i * 10U], &iot);
		memset(&m, 0, sizeof(m));
		m.unit = (u8)unit;
		m.slot = (u8)slot;

		/* Fix 4.14 CuIotToMdinf bug: check empty mdnm/mdid or missing window. */
		if ((!iot.mdnm && !iot.mdid) || (!iot.ioad && !iot.ioed)) {
			f3rp70_bus_subunit_write_mod(ops, unit, slot, &m);
			continue;
		}

		m.mdnm = iot.mdnm;
		m.ioad = (f3rp70_bus_access_wordswap(iot.ioad) &
			  F3RP70_BUS_ADDRESS_MASK) |
			 F3RP70_BUS_IOBUS_TOP;
		m.ioed = (f3rp70_bus_access_wordswap(iot.ioed) &
			  F3RP70_BUS_ADDRESS_MASK) |
			 F3RP70_BUS_IOBUS_TOP;
		m.cardid = (u16)((u16)iot.mdid << 8);
		m.mdif0 = iot.mdif;

		if (f3rp70_bus_subunit_mem_read16s(ops, m.ioad + 2U,
						   &mdif1, 1U)) {
			f3rp70_bus_subunit_clear_mod(&m);
			f3rp70_bus_subunit_write_mod(ops, unit, slot, &m);
			continue;
		}
		m.mdif1 = mdif1;

		(void)f3rp70_bus_subunit_ga_wr8(ops,
						m.ioad + F3RP70_BUS_IOGA_SCADST,
						F3RP70_BUS_SUB_SCADST_DONE);

		if (m.cardid & F3RP70_BUS_SUB_CARD_MAF_BIT) {
			if (f3rp70_bus_subunit_inf_maf(ops, &m))
				f3rp70_bus_subunit_clear_mod(&m);
		} else {
			if (f3rp70_bus_subunit_inf_mod(ops, &m))
				f3rp70_bus_subunit_clear_mod(&m);
		}

		if (slave_a < m.ioed)
			slave_a = m.ioed;
		f3rp70_bus_subunit_write_mod(ops, unit, slot, &m);
	}

	/* Mirror 4.14 CuIotToMdinf ioadpt tracking (add-on CPU never allocates). */
	ops->write32(ops->context, F3RP70_BUS_REG_SYS,
		     F3RP70_BUS_SYS_IOADPT, slave_a);
}

int f3rp70_bus_subunit_sync_unit(const struct f3rp70_bus_mmio_ops *ops,
				 unsigned int unit, bool *changed)
{
	unsigned int first_u, last_u, u;
	bool any_changed = false;

	if (!ops || !changed || unit >= F3RP70_BUS_UNITS)
		return -EINVAL;

	*changed = false;
	first_u = unit ? unit : 1U;
	last_u = unit ? unit : (F3RP70_BUS_UNITS - 1U);

	for (u = first_u; u <= last_u; u++) {
		u16 remote_words[F3RP70_BUS_IOT_UNIT_BYTES / 2U];
		u32 remote_addr = F3RP70_BUS_IOBUS_TOP +
				  F3RP70_BUS_MAIN_CPU_OFF +
				  F3RP70_BUS_COM_IOT_BASE +
				  u * F3RP70_BUS_IOT_UNIT_BYTES;
		unsigned int local_base = F3RP70_BUS_COM_IOT_BASE +
					  u * F3RP70_BUS_IOT_UNIT_BYTES;
		unsigned int w;
		bool unit_diff = false;
		int ret;

		ret = f3rp70_bus_subunit_mem_read16s(ops, remote_addr,
						     remote_words,
						     F3RP70_BUS_IOT_UNIT_BYTES / 2U);
		if (ret) {
			*changed = any_changed;
			return ret;
		}

		for (w = 0; w < F3RP70_BUS_IOT_UNIT_BYTES / 2U; w++) {
			u16 local_w = ops->read16(ops->context,
						  F3RP70_BUS_REG_COM,
						  local_base + w * 2U);

			if (remote_words[w] != local_w)
				unit_diff = true;
		}

		if (!unit_diff)
			continue;

		for (w = 0; w < F3RP70_BUS_IOT_UNIT_BYTES / 2U; w++)
			ops->write16(ops->context, F3RP70_BUS_REG_COM,
				     local_base + w * 2U, remote_words[w]);

		f3rp70_bus_subunit_iot_to_mod(ops, u, remote_words);
		any_changed = true;
	}

	*changed = any_changed;
	return 0;
}
