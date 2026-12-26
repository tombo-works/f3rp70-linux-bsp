/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_BUS_H
#define F3RP70_BUS_H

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

struct device;
struct f3rp70_bus;

#define F3RP70_BUS_UNITS		8U
#define F3RP70_BUS_SLOTS		16U
#define F3RP70_BUS_CPU_SLOTS		4U
#define F3RP70_BUS_PRIMARY_CPUNO	1U
#define F3RP70_BUS_MOD_COUNT		(F3RP70_BUS_UNITS * F3RP70_BUS_SLOTS)
#define F3RP70_BUS_WORD_BYTES		2U
#define F3RP70_BUS_IO_MAX_WORDS		2U
#define F3RP70_BUS_IRQ_MASK_WORDS	4U
#define F3RP70_BUS_ADDRESS_MASK		0x3ffffU
#define F3RP70_BUS_SYS_ID_BYTES		16U
#define F3RP70_BUS_SYS_REV_BYTES	8U
#define F3RP70_BUS_CPU_ALM_FACTOR_WORDS	16U
#define F3RP70_BUS_MOD_TYPE_EXTR	0xf100U
#define F3RP70_BUS_DMA_CHANNELS		5U
#define F3RP70_BUS_DMA_BUF_SIZE		0x1000U
#define F3RP70_BUS_DMA_FLC_CHANNEL	3U
#define F3RP70_BUS_DMA_FLC_SIZE		0x9d10U

/*
 * BIC provides two hardware I/O access banks:
 *   Bank 0 (ISR): returns positive raw HW error byte on bus fault.
 *   Bank 1 (task/32-bit/remote CPU): returns negated -F3RP70_BUS_ERR_*.
 */
#define F3RP70_BUS_BIC_BANK_ISR		0U
#define F3RP70_BUS_BIC_BANK_TASK	1U
#define F3RP70_BUS_BIC_BANK_MAX		F3RP70_BUS_BIC_BANK_TASK

/*
 * Legacy 4.14 bank 1 I/O bus error codes (f3rp7x_bus_acs.c / m3io.h).
 * Kernel APIs return the negated value (-F3RP70_BUS_ERR_*).
 *   264: S_m3io_BUS_ERROR_NR, 265: S_m3io_BUS_ERROR_BR,
 *   266: S_m3io_BUS_ERROR_RDP, 267: S_m3io_BUS_ERROR_MF,
 *   268: S_m3io_BUS_ERROR_DT, 357: S_m3io_INTERNAL_ERROR
 */
#define F3RP70_BUS_ERR_BASE		256
#define F3RP70_BUS_ERR_NO_RESPONSE	(F3RP70_BUS_ERR_BASE + 8)   /* 264 */
#define F3RP70_BUS_ERR_BUS_RESPONSE	(F3RP70_BUS_ERR_BASE + 9)   /* 265 */
#define F3RP70_BUS_ERR_READ_PARITY	(F3RP70_BUS_ERR_BASE + 10)  /* 266 */
#define F3RP70_BUS_ERR_MODULE_FAILURE	(F3RP70_BUS_ERR_BASE + 11)  /* 267 */
#define F3RP70_BUS_ERR_DATA_TIMEOUT	(F3RP70_BUS_ERR_BASE + 12)  /* 268 */
#define F3RP70_BUS_ERR_INTERNAL		(F3RP70_BUS_ERR_BASE + 101) /* 357 */

/* COM region CPU DCA/CCA/CRA layout offsets shared with m3cpu and m3mcom. */
#define F3RP70_BUS_COM_SIZE		0x8000U
#define F3RP70_BUS_CPU_CCA_BASE		0x4c00U
#define F3RP70_BUS_CPU_CCA_REQ_FLAGS	(F3RP70_BUS_CPU_CCA_BASE + 0x20U)
#define F3RP70_BUS_CPU_CCA_RES_FLAGS	(F3RP70_BUS_CPU_CCA_BASE + 0x38U)
#define F3RP70_BUS_CPU_CCA_FLAG_STRIDE	2U
#define F3RP70_BUS_CPU_CCA_REQ_BUF	(F3RP70_BUS_CPU_CCA_BASE + 0x100U)
#define F3RP70_BUS_CPU_CCA_RES_BUF	(F3RP70_BUS_CPU_CCA_BASE + 0x1100U)
#define F3RP70_BUS_CPU_DCA_BASE		0x7700U
#define F3RP70_BUS_CPU_DCA_STRIDE	256U
#define F3RP70_BUS_CPU_CMI_BASE		0x7f00U
#define F3RP70_BUS_CPU_CMI_COMAPTR_OFF	6U
#define F3RP70_BUS_CPU_CRA_SIZE		0x2200U
#define F3RP70_BUS_CPU_CRA_WORDS \
	(F3RP70_BUS_CPU_CRA_SIZE / F3RP70_BUS_WORD_BYTES)
#define F3RP70_BUS_CPU_CCA_BUF_SIZE	1024U
#define F3RP70_BUS_CPU_DCA_PUSH		10U
#define F3RP70_BUS_CPU_DCA_POP		12U

#define F3RP70_BUS_IRQ_SRC_SLOT1_BIT	0x8000U
#define F3RP70_BUS_IRQ_SRC_IO_BIT	0x0080U

static inline unsigned int f3rp70_bus_module_index(unsigned int unit,
						   unsigned int slot)
{
	if (unit >= F3RP70_BUS_UNITS || !slot || slot > F3RP70_BUS_SLOTS)
		return F3RP70_BUS_MOD_COUNT;
	return unit * F3RP70_BUS_SLOTS + (slot - 1U);
}

static inline u16 f3rp70_bus_irq_source_mask(unsigned int self_slot)
{
	if (!self_slot || self_slot > F3RP70_BUS_CPU_SLOTS)
		return 0U;
	return (u16)((F3RP70_BUS_IRQ_SRC_SLOT1_BIT >> (self_slot - 1U)) |
		     F3RP70_BUS_IRQ_SRC_IO_BIT);
}

struct f3rp70_bus_system {
	u8 sys_id[F3RP70_BUS_SYS_ID_BYTES];
	u8 sys_rev[F3RP70_BUS_SYS_REV_BYTES];
	u32 cpuno;
	u32 cpumlt;
	u32 self_slot;
	u32 cpuad[F3RP70_BUS_CPU_SLOTS];
};

struct f3rp70_bus_module_info {
	unsigned int unit;
	unsigned int slot;
	u16 cardid;
	u16 type;
	u16 subtype;
	u32 name;
	u32 address;
	u32 end;
	u16 input_offset;
	u16 output_offset;
	u16 register_offset;
	u16 register_bytes;
	u8 input_bytes;
	u8 output_bytes;
	u16 status_offset;
	u16 mask_offset;
	u16 mode_offset;
	u16 mode_bytes;
	u8 status_bytes;
	u8 mask_bytes;
	u8 prepared;
	u16 req_coms;
	u16 req_come;
	u16 res_coms;
	u16 res_come;
};

enum f3rp70_bus_space {
	F3RP70_BUS_SPACE_MEMORY,
	F3RP70_BUS_SPACE_REGISTER,
};

/* Target slot location and access width for range-checked I/O transfers. */
struct f3rp70_bus_io_addr {
	enum f3rp70_bus_space space;
	unsigned int bank;	/* F3RP70_BUS_BIC_BANK_ISR or F3RP70_BUS_BIC_BANK_TASK */
	unsigned int width;	/* 1, 2, or 4 bytes per transfer element */
	unsigned int unit;
	unsigned int slot;
	unsigned int offset;	/* byte offset from module base address */
};

struct f3rp70_bus_io_irq_state {
	int qid;
	unsigned int words;
	u16 mask[F3RP70_BUS_IRQ_MASK_WORDS];
	u32 sndcnt;
	u16 errcnt_io;
	u16 errcnt_pass;
	u16 errcnt_bus;
	u32 errcode_io;
	u32 errcode_bus;
};

enum f3rp70_bus_ras_source {
	F3RP70_BUS_RAS_POWER,
	F3RP70_BUS_RAS_LINE,
};

/*
 * BIC IODMAC transfer descriptor between the 4 KiB on-chip DMA buffer
 * and a caller-validated I/O bus address.
 */
struct f3rp70_bus_dma_req {
	unsigned int channel;	 /* 0..4 */
	unsigned int mem_offset; /* byte offset in DMA buffer (0..0x0fff) */
	u32 io_addr;		 /* validated I/O bus byte address */
	unsigned int count;	 /* transfer elements (16-bit or 32-bit) */
	unsigned int width;	 /* 2 or 4 bytes */
	bool is_read;		 /* true: I/O -> DMA buf, false: DMA buf -> I/O */
	bool burst;		 /* true: 16-bit burst mode (0x23 / 0x21) */
};

/* 1. Lifecycle (sleepable; handle survives unbind and then returns -ENODEV). */
int f3rp70_bus_get(struct device *supplier, struct f3rp70_bus **bus);
int f3rp70_bus_get_active(struct f3rp70_bus **bus);
void f3rp70_bus_put(struct f3rp70_bus *bus);

/* 2. System and module table information. */
int f3rp70_bus_get_system(struct f3rp70_bus *bus,
			  struct f3rp70_bus_system *system);
int f3rp70_bus_read_modules(struct f3rp70_bus *bus, unsigned int unit,
			    unsigned int first_slot, unsigned int count,
			    struct f3rp70_bus_module_info *modules);
int f3rp70_bus_mark_module_prepared(struct f3rp70_bus *bus,
				    unsigned int unit, unsigned int slot);

/*
 * 3. Range-checked I/O slot access and IRQ table projection (m3io).
 * @count specifies the number of elements of size addr->width bytes (1..2).
 * Return values for io_read/io_write/io_update_masked32:
 *   0: success
 *   negative: standard -errno (-EINVAL/-ENODEV/-ETIMEDOUT/-EPROTO) or
 *             negated bank 1 bus error codes (-F3RP70_BUS_ERR_*)
 *   positive: raw hardware error byte from bank 0 (F3RP70_BUS_BIC_BANK_ISR)
 */
int f3rp70_bus_io_read(struct f3rp70_bus *bus,
		       const struct f3rp70_bus_io_addr *addr,
		       void *data, unsigned int count);
int f3rp70_bus_io_write(struct f3rp70_bus *bus,
			const struct f3rp70_bus_io_addr *addr,
			const void *data, unsigned int count);
int f3rp70_bus_io_update_masked32(struct f3rp70_bus *bus,
				  const struct f3rp70_bus_io_addr *addr,
				  const u32 *data_mask_pairs,
				  unsigned int count);
int f3rp70_bus_io_set_irq_table(struct f3rp70_bus *bus,
				unsigned int unit, unsigned int slot,
				const struct f3rp70_bus_io_irq_state *state);

/*
 * 4. CPU communication area and IRQ table projection (m3cpu).
 * Note units: remote_{read,write}16 take a byte @byte_offset and 16-bit @words;
 * cra_{read,write}16 take a 16-bit @word_offset and 16-bit @words.
 */
int f3rp70_bus_cpu_read8(struct f3rp70_bus *bus, unsigned int offset,
			 u8 *value);
int f3rp70_bus_cpu_read16(struct f3rp70_bus *bus, unsigned int offset,
			  u16 *value);
int f3rp70_bus_cpu_write8(struct f3rp70_bus *bus, unsigned int offset,
			  u8 value);
int f3rp70_bus_cpu_write16(struct f3rp70_bus *bus, unsigned int offset,
			   u16 value);
int f3rp70_bus_cpu_ack(struct f3rp70_bus *bus);
int f3rp70_bus_cpu_signal_slot(struct f3rp70_bus *bus,
			       unsigned int target_slot);
int f3rp70_bus_cpu_remote_read16(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 unsigned int byte_offset, u16 *buf,
				 unsigned int words);
int f3rp70_bus_cpu_remote_write16(struct f3rp70_bus *bus,
				  unsigned int target_slot,
				  unsigned int byte_offset, const u16 *buf,
				  unsigned int words);
int f3rp70_bus_cpu_cra_read16(struct f3rp70_bus *bus,
			      unsigned int target_slot,
			      unsigned int word_offset, u16 *buf,
			      unsigned int words);
int f3rp70_bus_cpu_cra_write16(struct f3rp70_bus *bus,
			       unsigned int target_slot,
			       unsigned int word_offset, const u16 *buf,
			       unsigned int words);
int f3rp70_bus_cpu_cca_write_req(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 const u8 *buf, size_t len);
int f3rp70_bus_cpu_cca_read_res_size(struct f3rp70_bus *bus,
				     unsigned int target_slot, u16 *data_size);
int f3rp70_bus_cpu_cca_read_res(struct f3rp70_bus *bus,
				unsigned int target_slot,
				u8 *buf, size_t len);
int f3rp70_bus_cpu_cca_set_flags(struct f3rp70_bus *bus,
				 unsigned int target_slot, u8 end_flag,
				 u8 res_flag, u8 req_flag);
int f3rp70_bus_cpu_cca_read_res_flag(struct f3rp70_bus *bus,
				     unsigned int target_slot, u8 *res_flag);
int f3rp70_bus_cpu_cca_read_req_flag(struct f3rp70_bus *bus,
				     unsigned int target_slot, u8 *req_flag);
int f3rp70_bus_cpu_cca_read_req(struct f3rp70_bus *bus,
				unsigned int target_slot, size_t offset,
				u8 *buf, size_t len);
int f3rp70_bus_cpu_cca_write_res(struct f3rp70_bus *bus,
				 unsigned int target_slot,
				 const u8 *buf, size_t len);
int f3rp70_bus_cpu_cca_complete_res(struct f3rp70_bus *bus,
				    unsigned int target_slot);
int f3rp70_bus_cpu_read_factors(struct f3rp70_bus *bus, u16 *err_factor,
				u16 *alm_factors);
int f3rp70_bus_cpu_set_progrun(struct f3rp70_bus *bus, bool running);
int f3rp70_bus_cpu_set_irq_table(struct f3rp70_bus *bus,
				 unsigned int slot, int qid);

/* 5. RAS BIC and PL ICR alarm control/status registers (m3ras). */
int f3rp70_bus_ras_read_control(struct f3rp70_bus *bus,
				enum f3rp70_bus_ras_source source, u8 *value);
int f3rp70_bus_ras_write_control(struct f3rp70_bus *bus,
				 enum f3rp70_bus_ras_source source, u8 value);
int f3rp70_bus_ras_read_status(struct f3rp70_bus *bus,
			       enum f3rp70_bus_ras_source source, u8 *value);
int f3rp70_bus_ras_write_status(struct f3rp70_bus *bus,
				enum f3rp70_bus_ras_source source, u8 value);
int f3rp70_bus_ras_read_alarm_control(struct f3rp70_bus *bus, u32 *value);
int f3rp70_bus_ras_write_alarm_control(struct f3rp70_bus *bus, u32 value);
int f3rp70_bus_ras_read_alarm_status(struct f3rp70_bus *bus, u32 *value);
int f3rp70_bus_ras_reset(struct f3rp70_bus *bus);
int f3rp70_bus_ras_read_cpu_status(struct f3rp70_bus *bus,
				   unsigned int target_slot, u8 *status);
int f3rp70_bus_ras_send_cpu_fail(struct f3rp70_bus *bus,
				 unsigned int target_slot);
int f3rp70_bus_ras_assert_system_fail(struct f3rp70_bus *bus);
int f3rp70_bus_ras_read_lr_status(struct f3rp70_bus *bus, unsigned int slot,
				  u32 *status);

/* 6. Hardware watchdog control registers (m3wdt; atomic/PREEMPT_RT-safe). */
int f3rp70_bus_wdt_start(struct f3rp70_bus *bus, bool reset_on_timeout);
int f3rp70_bus_wdt_stop(struct f3rp70_bus *bus);
int f3rp70_bus_wdt_kick(struct f3rp70_bus *bus);

/*
 * 7. BIC IODMAC and on-chip DMA / FLC DPRAM buffers (m3io/m3flnet; dma_lock).
 * Note units: flc_{burst,read,write} take a byte offset (@flc_offset /
 * @byte_offset) and 16-bit @words.
 * Return values for dma_wait (and dma_start/dma_flc_burst on ch 3 contention):
 *   0: completed (or idle channel with status == 0)
 *   -EBUSY: DMAC channel 3 is in use by another transaction (FLC vs I/O DMA)
 *   -EIO: hardware DMA error (status cleared via STCL)
 *   -ETIMEDOUT: bounded wait expired (status cleared via STCL)
 *   -EINVAL / -ENODEV: invalid parameter or unpublished bus handle
 */
int f3rp70_bus_dma_start(struct f3rp70_bus *bus,
			 const struct f3rp70_bus_dma_req *req);
int f3rp70_bus_dma_wait(struct f3rp70_bus *bus, unsigned int channel,
			unsigned int timeout_ms);
int f3rp70_bus_dma_buf_read(struct f3rp70_bus *bus, unsigned int offset,
			    void *data, size_t bytes);
int f3rp70_bus_dma_buf_write(struct f3rp70_bus *bus, unsigned int offset,
			     const void *data, size_t bytes);
int f3rp70_bus_dma_flc_burst(struct f3rp70_bus *bus, unsigned int flc_offset,
			     u32 io_addr, unsigned int words, bool is_read,
			     unsigned int timeout_ms);
int f3rp70_bus_dma_flc_read(struct f3rp70_bus *bus, unsigned int byte_offset,
			    u16 *data, unsigned int words);
int f3rp70_bus_dma_flc_write(struct f3rp70_bus *bus, unsigned int byte_offset,
			     const u16 *data, unsigned int words);
int f3rp70_bus_dma_flc_zero(struct f3rp70_bus *bus);

/*
 * 8. Extension-unit (subunit) detection, table sync, and topology updates.
 * Note: iot_notifier callbacks run after bus->lock is released, so subscribers
 * may safely invoke sleepable f3rp70-bus APIs (e.g. remote CPU DCA sends).
 * Return values for f3rp70_bus_io_probe_stray_lr():
 *   > 0 with *unit_mask_out != 0: extension-unit (1..7) LR interrupt(s) cleared;
 *       bit (1U << unit) set for each detected extension unit
 *   > 0 with *unit_mask_out == 0: Unit 0 parent LR interrupt cleared
 *   0: no pending LR stray interrupt source found
 *   < 0: -EINVAL / -ENODEV / -ETIMEDOUT
 */
int f3rp70_bus_io_lr_dummy_read(struct f3rp70_bus *bus);
int f3rp70_bus_io_probe_stray_lr(struct f3rp70_bus *bus,
				 unsigned int *unit_mask_out);
int f3rp70_bus_subunit_scan(struct f3rp70_bus *bus, unsigned int unit,
			    bool *changed);
int f3rp70_bus_subunit_sync_addon(struct f3rp70_bus *bus, unsigned int unit,
				  bool *changed);
u32 f3rp70_bus_iot_generation(struct f3rp70_bus *bus);
#ifdef __KERNEL__
struct notifier_block;
int f3rp70_bus_register_iot_notifier(struct f3rp70_bus *bus,
				     struct notifier_block *nb);
int f3rp70_bus_unregister_iot_notifier(struct f3rp70_bus *bus,
				       struct notifier_block *nb);
#endif

#endif
