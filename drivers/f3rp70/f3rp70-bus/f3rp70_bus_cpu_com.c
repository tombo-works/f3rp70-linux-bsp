// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/types.h>
#else
#include <errno.h>
#endif

#include "f3rp70_bus_cpu_com.h"

static bool f3rp70_bus_cpu_com_payload(unsigned int offset)
{
	return offset >= F3RP70_BUS_CPU_DCA_BASE &&
	       offset < F3RP70_BUS_CPU_CMI_BASE &&
	       (offset - F3RP70_BUS_CPU_DCA_BASE) % F3RP70_BUS_CPU_DCA_STRIDE >=
	       F3RP70_BUS_CPU_DCA_PAYLOAD;
}

int f3rp70_bus_cpu_com_read8(const struct f3rp70_bus_mmio_ops *ops,
			     unsigned int offset, u8 *value)
{
	if (!ops || !value || !f3rp70_bus_cpu_com_payload(offset))
		return -EINVAL;
	*value = ops->read8(ops->context, F3RP70_BUS_REG_COM, offset);
	return 0;
}

int f3rp70_bus_cpu_com_read16(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int offset, u16 *value)
{
	bool cmi = offset == F3RP70_BUS_CPU_CMI_BASE + F3RP70_BUS_CPU_CMI_PROGRUN ||
		   (offset >= F3RP70_BUS_CPU_CMI_BASE +
			      F3RP70_BUS_CPU_CMI_COMAPTR_OFF &&
		    offset < F3RP70_BUS_CPU_CMI_BASE +
			     F3RP70_BUS_CPU_CMI_COMAPTR_OFF +
			     F3RP70_BUS_CPU_RINGS * F3RP70_BUS_WORD_BYTES);
	bool dca = offset >= F3RP70_BUS_CPU_DCA_BASE &&
		   offset < F3RP70_BUS_CPU_CMI_BASE &&
		   (offset - F3RP70_BUS_CPU_DCA_BASE) % F3RP70_BUS_CPU_DCA_STRIDE <
		   F3RP70_BUS_CPU_DCA_PAYLOAD;

	if (!ops || !value || (offset & 1) || (!cmi && !dca))
		return -EINVAL;
	*value = ops->read16(ops->context, F3RP70_BUS_REG_COM, offset);
	return 0;
}

int f3rp70_bus_cpu_com_write8(const struct f3rp70_bus_mmio_ops *ops,
			      unsigned int offset, u8 value)
{
	if (!ops || !f3rp70_bus_cpu_com_payload(offset))
		return -EINVAL;
	ops->write8(ops->context, F3RP70_BUS_REG_COM, offset, value);
	return 0;
}

int f3rp70_bus_cpu_com_write16(const struct f3rp70_bus_mmio_ops *ops,
			       unsigned int offset, u16 value)
{
	unsigned int field, base;

	if (!ops || offset < F3RP70_BUS_CPU_DCA_BASE ||
	    offset >= F3RP70_BUS_CPU_CMI_BASE)
		return -EINVAL;
	field = (offset - F3RP70_BUS_CPU_DCA_BASE) % F3RP70_BUS_CPU_DCA_STRIDE;
	base = offset - field;
	if ((field != F3RP70_BUS_CPU_DCA_PUSH && field != F3RP70_BUS_CPU_DCA_POP) ||
	    (value & 1) || value < base + F3RP70_BUS_CPU_DCA_PAYLOAD ||
	    value >= base + F3RP70_BUS_CPU_DCA_STRIDE)
		return -EINVAL;
	ops->write16(ops->context, F3RP70_BUS_REG_COM, offset, value);
	return 0;
}

int f3rp70_bus_cpu_com_ack(const struct f3rp70_bus_mmio_ops *ops)
{
	unsigned int i;

	if (!ops)
		return -EINVAL;
	for (i = 0; i < F3RP70_BUS_BIC_CPU_IRQ_LANES; i++)
		ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW,
			    f3rp70_bus_cpu_irq_lane(i),
			    F3RP70_BUS_BIC_CPU_IRQ_ACK);
	return 0;
}

int f3rp70_bus_cpu_com_signal(const struct f3rp70_bus_mmio_ops *ops)
{
	if (!ops)
		return -EINVAL;
	ops->write8(ops->context, F3RP70_BUS_REG_BIC_LOW,
		    F3RP70_BUS_BIC_CPU_IRQ_SET, F3RP70_BUS_BIC_CPU_IRQ_VALUE);
	return 0;
}

int f3rp70_bus_cpu_com_signal_slot(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int self_slot,
				   unsigned int target_slot)
{
	unsigned int stride = F3RP70_BUS_BIC_BANK_STRIDE;
	u32 bus_addr;
	int ret;

	if (!ops || !self_slot || self_slot > F3RP70_BUS_CPU_SLOTS ||
	    !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	if (target_slot == self_slot)
		return f3rp70_bus_cpu_com_signal(ops);

	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	bus_addr = F3RP70_BUS_BIC_CPU_IRQ_REM_BASE +
		   (target_slot - 1U) * F3RP70_BUS_BIC_CPU_IRQ_REM_STEP;
	f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
				      f3rp70_bus_access_wordswap(bus_addr));
	f3rp70_bus_access_bic_write8(ops,
				     F3RP70_BUS_BIC_DATA + stride +
				     F3RP70_BUS_BIC_DATA_BYTE_LANE,
				     F3RP70_BUS_BIC_CPU_IRQ_VALUE);
	f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
				     F3RP70_BUS_CMD_IO_WRITE8);
	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	return f3rp70_bus_access_bank_error(ops, F3RP70_BUS_BIC_BANK_TASK);
}

static int f3rp70_bus_cpu_com_validate_cpuad(u32 cpuad)
{
	if (!cpuad)
		return -ENODEV;
	/*
	 * SYS.cpuad must be 16-bit aligned, must not wrap u32, and its 32 KiB
	 * COM window must fit within a single 256 KiB bus slot window.
	 */
	if ((cpuad & 1U) || cpuad > ~0U - F3RP70_BUS_COM_SIZE ||
	    (cpuad & F3RP70_BUS_ADDRESS_MASK) >
	    (F3RP70_BUS_ADDRESS_MASK + 1U) - F3RP70_BUS_COM_SIZE)
		return -EPROTO;
	return 0;
}

int f3rp70_bus_cpu_com_remote_read16(const struct f3rp70_bus_mmio_ops *ops,
				     u32 cpuad, unsigned int offset,
				     u16 *buf, unsigned int words)
{
	unsigned int i, stride = F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	if (!ops || !buf || !words || (offset & 1U) ||
	    offset >= F3RP70_BUS_COM_SIZE ||
	    words > (F3RP70_BUS_COM_SIZE - offset) / F3RP70_BUS_WORD_BYTES)
		return -EINVAL;
	ret = f3rp70_bus_cpu_com_validate_cpuad(cpuad);
	if (ret)
		return ret;

	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	for (i = 0; i < words; i++) {
		u32 encoded = f3rp70_bus_access_wordswap(cpuad + offset +
							 i * F3RP70_BUS_WORD_BYTES);

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     F3RP70_BUS_CMD_MEM_READ16);
		ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops,
						   F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
		buf[i] = f3rp70_bus_access_bic_read16(ops,
						      F3RP70_BUS_BIC_DATA +
						      stride);
	}
	return 0;
}

int f3rp70_bus_cpu_com_remote_write16(const struct f3rp70_bus_mmio_ops *ops,
				      u32 cpuad, unsigned int offset,
				      const u16 *buf, unsigned int words)
{
	unsigned int i, stride = F3RP70_BUS_BIC_BANK_STRIDE;
	int ret;

	if (!ops || !buf || !words || (offset & 1U) ||
	    offset >= F3RP70_BUS_COM_SIZE ||
	    words > (F3RP70_BUS_COM_SIZE - offset) / F3RP70_BUS_WORD_BYTES)
		return -EINVAL;
	ret = f3rp70_bus_cpu_com_validate_cpuad(cpuad);
	if (ret)
		return ret;

	ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
	if (ret)
		return ret;
	for (i = 0; i < words; i++) {
		u32 encoded = f3rp70_bus_access_wordswap(cpuad + offset +
							 i * F3RP70_BUS_WORD_BYTES);

		f3rp70_bus_access_bic_write32(ops, F3RP70_BUS_BIC_ADDRESS + stride,
					      encoded);
		f3rp70_bus_access_bic_write16(ops, F3RP70_BUS_BIC_DATA + stride,
					      buf[i]);
		f3rp70_bus_access_bic_write8(ops, F3RP70_BUS_BIC_COMMAND + stride,
					     F3RP70_BUS_CMD_MEM_WRITE16);
		ret = f3rp70_bus_access_bic_wait(ops, F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
		ret = f3rp70_bus_access_bank_error(ops,
						   F3RP70_BUS_BIC_BANK_TASK);
		if (ret)
			return ret;
	}
	return 0;
}

int f3rp70_bus_cpu_com_set_progrun(const struct f3rp70_bus_mmio_ops *ops,
				   bool running)
{
	if (!ops)
		return -EINVAL;
	ops->write16(ops->context, F3RP70_BUS_REG_COM,
		     F3RP70_BUS_CPU_CMI_BASE + F3RP70_BUS_CPU_CMI_PROGRUN,
		     running ? 1U : 0U);
	return 0;
}

int f3rp70_bus_cpu_com_read_factors(const struct f3rp70_bus_mmio_ops *ops,
				    u16 *err_factor, u16 *alm_factors)
{
	unsigned int i;

	if (!ops || (!err_factor && !alm_factors))
		return -EINVAL;
	if (err_factor)
		*err_factor = ops->read16(ops->context, F3RP70_BUS_REG_COM,
					  F3RP70_BUS_CPU_CMI_BASE +
					  F3RP70_BUS_CPU_CMI_ERRLDFCT);
	if (alm_factors) {
		for (i = 0; i < F3RP70_BUS_CPU_ALM_FACTOR_WORDS; i++)
			alm_factors[i] = ops->read16(ops->context,
						     F3RP70_BUS_REG_COM,
						     F3RP70_BUS_CPU_CMI_BASE +
						     F3RP70_BUS_CPU_CMI_ALMLDFCT +
						     i * F3RP70_BUS_WORD_BYTES);
	}
	return 0;
}

static int f3rp70_bus_cpu_com_cra_resolve(const struct f3rp70_bus_mmio_ops *ops,
					  u32 cpuad, unsigned int *base_out)
{
	u16 craptr = 0;
	int ret;

	if (!cpuad)
		return -ENODEV;
	ret = f3rp70_bus_cpu_com_remote_read16(ops, cpuad,
					       F3RP70_BUS_CPU_CMI_BASE +
					       F3RP70_BUS_CPU_CMI_CRAPTR,
					       &craptr, 1);
	if (ret)
		return ret;
	if (!craptr || (craptr & 1U) ||
	    craptr > F3RP70_BUS_COM_SIZE - F3RP70_BUS_CPU_CRA_SIZE)
		return -EPROTO;
	*base_out = craptr;
	return 0;
}

int f3rp70_bus_cpu_com_cra_read16(const struct f3rp70_bus_mmio_ops *ops,
				  unsigned int self_slot,
				  unsigned int target_slot, u32 cpuad,
				  unsigned int word_offset, u16 *buf,
				  unsigned int words)
{
	unsigned int base, i;
	int ret;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS || !words ||
	    word_offset > F3RP70_BUS_CPU_CRA_WORDS ||
	    words > F3RP70_BUS_CPU_CRA_WORDS - word_offset)
		return -EINVAL;
	/*
	 * Local CPU CRA always lives at fixed offset F3RP70_BUS_CPU_CRA_BASE,
	 * whereas heterogeneous remote sequence CPUs advertise their CRA base
	 * dynamically via cmi.craptr.
	 */
	if (target_slot == self_slot) {
		base = F3RP70_BUS_CPU_CRA_BASE +
		       word_offset * F3RP70_BUS_WORD_BYTES;
		for (i = 0; i < words; i++)
			buf[i] = ops->read16(ops->context, F3RP70_BUS_REG_COM,
					     base + i * F3RP70_BUS_WORD_BYTES);
		return 0;
	}
	ret = f3rp70_bus_cpu_com_cra_resolve(ops, cpuad, &base);
	if (ret)
		return ret;
	return f3rp70_bus_cpu_com_remote_read16(ops, cpuad,
						base + word_offset *
						F3RP70_BUS_WORD_BYTES,
						buf, words);
}

int f3rp70_bus_cpu_com_cra_write16(const struct f3rp70_bus_mmio_ops *ops,
				   unsigned int self_slot,
				   unsigned int target_slot, u32 cpuad,
				   unsigned int word_offset,
				   const u16 *buf, unsigned int words)
{
	unsigned int base, i;
	int ret;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS || !words ||
	    word_offset > F3RP70_BUS_CPU_CRA_WORDS ||
	    words > F3RP70_BUS_CPU_CRA_WORDS - word_offset)
		return -EINVAL;
	if (target_slot == self_slot) {
		base = F3RP70_BUS_CPU_CRA_BASE +
		       word_offset * F3RP70_BUS_WORD_BYTES;
		for (i = 0; i < words; i++)
			ops->write16(ops->context, F3RP70_BUS_REG_COM,
				     base + i * F3RP70_BUS_WORD_BYTES, buf[i]);
		return 0;
	}
	ret = f3rp70_bus_cpu_com_cra_resolve(ops, cpuad, &base);
	if (ret)
		return ret;
	return f3rp70_bus_cpu_com_remote_write16(ops, cpuad,
						 base + word_offset *
						 F3RP70_BUS_WORD_BYTES,
						 buf, words);
}

int f3rp70_bus_cpu_com_cca_write_req(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot,
				     const u8 *buf, size_t len)
{
	unsigned int slot, req_base, res_base;
	size_t i;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	slot = target_slot - 1U;
	req_base = F3RP70_BUS_CPU_CCA_REQ_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	res_base = F3RP70_BUS_CPU_CCA_RES_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	/* Write request bytes directly and zero only the request tail + response buffer. */
	for (i = 0; i < len; i++)
		ops->write8(ops->context, F3RP70_BUS_REG_COM, req_base + i,
			    buf[i]);
	for (i = len; i < F3RP70_BUS_CPU_CCA_BUF_SIZE; i++)
		ops->write8(ops->context, F3RP70_BUS_REG_COM, req_base + i, 0U);
	for (i = 0; i < F3RP70_BUS_CPU_CCA_BUF_SIZE; i++)
		ops->write8(ops->context, F3RP70_BUS_REG_COM, res_base + i, 0U);
	return 0;
}

int f3rp70_bus_cpu_com_cca_read_res_size(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u16 *data_size)
{
	unsigned int slot, res_base;

	if (!ops || !data_size || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	slot = target_slot - 1U;
	res_base = F3RP70_BUS_CPU_CCA_RES_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	*data_size = ops->read16(ops->context, F3RP70_BUS_REG_COM,
				 res_base + F3RP70_BUS_CPU_CCA_RES_SIZE_OFF);
	return 0;
}

int f3rp70_bus_cpu_com_cca_read_res(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int target_slot,
				    u8 *buf, size_t len)
{
	unsigned int slot, res_base;
	size_t i;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	slot = target_slot - 1U;
	res_base = F3RP70_BUS_CPU_CCA_RES_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	for (i = 0; i < len; i++)
		buf[i] = ops->read8(ops->context, F3RP70_BUS_REG_COM,
				    res_base + i);
	return 0;
}

int f3rp70_bus_cpu_com_cca_set_flags(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot, u8 end_flag,
				     u8 res_flag, u8 req_flag)
{
	unsigned int slot;

	if (!ops || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	slot = target_slot - 1U;
	/*
	 * Legacy hardware protocol requires writing end -> res -> req in
	 * strict order so the peer polling thread observes a consistent state.
	 */
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_REQ_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE, end_flag);
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_RES_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
		    F3RP70_BUS_CPU_CCA_FLAG_HI_OFF, res_flag);
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_REQ_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
		    F3RP70_BUS_CPU_CCA_FLAG_HI_OFF, req_flag);
	return 0;
}

int f3rp70_bus_cpu_com_cca_read_res_flag(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u8 *res_flag)
{
	unsigned int slot;

	if (!ops || !res_flag || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	slot = target_slot - 1U;
	*res_flag = ops->read8(ops->context, F3RP70_BUS_REG_COM,
			       F3RP70_BUS_CPU_CCA_RES_FLAGS +
			       slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
			       F3RP70_BUS_CPU_CCA_FLAG_HI_OFF);
	return 0;
}

int f3rp70_bus_cpu_com_cca_read_req_flag(const struct f3rp70_bus_mmio_ops *ops,
					 unsigned int target_slot,
					 u8 *req_flag)
{
	unsigned int slot;

	if (!ops || !req_flag || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	slot = target_slot - 1U;
	*req_flag = ops->read8(ops->context, F3RP70_BUS_REG_COM,
			       F3RP70_BUS_CPU_CCA_REQ_FLAGS +
			       slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
			       F3RP70_BUS_CPU_CCA_FLAG_HI_OFF);
	return 0;
}

int f3rp70_bus_cpu_com_cca_read_req(const struct f3rp70_bus_mmio_ops *ops,
				    unsigned int target_slot, size_t offset,
				    u8 *buf, size_t len)
{
	unsigned int slot, req_base;
	size_t i;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    offset >= F3RP70_BUS_CPU_CCA_BUF_SIZE ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE - offset)
		return -EINVAL;
	slot = target_slot - 1U;
	req_base = F3RP70_BUS_CPU_CCA_REQ_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	for (i = 0; i < len; i++)
		buf[i] = ops->read8(ops->context, F3RP70_BUS_REG_COM,
				    req_base + offset + i);
	return 0;
}

int f3rp70_bus_cpu_com_cca_write_res(const struct f3rp70_bus_mmio_ops *ops,
				     unsigned int target_slot,
				     const u8 *buf, size_t len)
{
	unsigned int slot, res_base;
	size_t i;

	if (!ops || !buf || !target_slot ||
	    target_slot > F3RP70_BUS_CPU_SLOTS ||
	    !len || len > F3RP70_BUS_CPU_CCA_BUF_SIZE)
		return -EINVAL;
	slot = target_slot - 1U;
	res_base = F3RP70_BUS_CPU_CCA_RES_BUF +
		   slot * F3RP70_BUS_CPU_CCA_BUF_SIZE;
	for (i = 0; i < len; i++)
		ops->write8(ops->context, F3RP70_BUS_REG_COM, res_base + i,
			    buf[i]);
	return 0;
}

int f3rp70_bus_cpu_com_cca_complete_res(const struct f3rp70_bus_mmio_ops *ops,
					unsigned int target_slot)
{
	unsigned int slot;

	if (!ops || !target_slot || target_slot > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;
	slot = target_slot - 1U;
	/*
	 * Legacy server completion writes MLNK_RES (0x0100) then MLNK_END
	 * (0x0001) so the client sees response-ready and request-cleared.
	 */
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_RES_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE, 0U);
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_RES_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
		    F3RP70_BUS_CPU_CCA_FLAG_HI_OFF, 1U);
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_REQ_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE, 1U);
	ops->write8(ops->context, F3RP70_BUS_REG_COM,
		    F3RP70_BUS_CPU_CCA_REQ_FLAGS +
		    slot * F3RP70_BUS_CPU_CCA_FLAG_STRIDE +
		    F3RP70_BUS_CPU_CCA_FLAG_HI_OFF, 0U);
	return 0;
}
