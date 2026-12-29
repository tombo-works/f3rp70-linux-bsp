/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3IO_INTERNAL_H
#define F3RP70_M3IO_INTERNAL_H

#include <linux/atomic.h>
#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/kref.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/workqueue.h>

#include "f3rp70_bus.h"
#include "f3rp70_sram.h"
#include "f3rp70_syshw.h"
#include "f3rp70_m3io.h"
#include "f3rp70_m3io_module.h"
#include "f3rp70_m3io_uapi.h"

static_assert(sizeof(struct m3io_notify_irq) == 16, "m3io_notify_irq ABI");
static_assert(sizeof(struct m3io_notify_mode) == 24, "m3io_notify_mode ABI");
static_assert(sizeof(struct m3io_module_address_member) == 36,
	      "m3io_module_address_member ABI");
static_assert(sizeof(struct m3io_module_address) == 580,
	      "m3io_module_address ABI");
static_assert(sizeof(struct m3io_module_id) == 66, "m3io_module_id ABI");
static_assert(sizeof(struct m3io_module_information) == 20,
	      "m3io_module_information ABI");
static_assert(sizeof(struct m3io_input_point) == 8, "m3io_input_point ABI");
static_assert(sizeof(struct m3io_output) == 24, "m3io_output ABI");
static_assert(sizeof(struct m3io_register) == 24, "m3io_register ABI");
static_assert(sizeof(struct m3io_data) == 24, "m3io_data ABI");
static_assert(sizeof(struct m3io_dma_param) == 24, "m3io_dma_param ABI");
static_assert(sizeof(struct m3io_mem_access) == 12, "m3io_mem_access ABI");

/*
 * FA-M3 logical I/O bus window starts at 0x00700000 in F3IOMOD_T.ioad;
 * 4.14 M3IO_GET_MODULE_ADDRESS reports slot offsets relative to this base.
 */
#define F3RP70_M3IO_LEGACY_ADDR_BASE	0x00700000U
#define F3RP70_M3IO_BYTE_BYTES		1U
#define F3RP70_M3IO_WORD_BITS		16U

/* Legacy F3IPB_T errcode_bus stage bits and IRQ storm limits. */
#define F3RP70_M3IO_BUS_ERR_STATUS_READ	0x40U
#define F3RP70_M3IO_BUS_ERR_STATUS_ACK	0x80U
#define F3RP70_M3IO_BUS_ERR_CTRL_CLEAR	0x100U
#define F3RP70_M3IO_UNEXPECTED_IRQ_LIMIT 10U
#define F3RP70_M3IO_STRAY_LR_QUIET_MS	1000U
#define F3RP70_M3IO_SRAM_LOG_LIMIT	8U

enum f3rp70_m3io_reg_action {
	F3RP70_M3IO_REG_ENABLE,
	F3RP70_M3IO_REG_DISABLE,
	F3RP70_M3IO_REG_MASK,
};

struct f3rp70_m3io_irq_counters {
	u32 sndcnt;
	u16 errcnt_io;
	u16 errcnt_pass;
	u32 errcode_io;
};

struct f3rp70_m3io_slot_state {
	int qid;
	unsigned int words;
	u16 mask[F3RP70_BUS_IRQ_MASK_WORDS];
	u32 sndcnt;
};

struct f3rp70_m3io {
	struct device *dev;
	struct f3rp70_bus *bus;
	struct f3rp70_syshw *syshw;
	struct kref ref;
	struct mutex lock; /* Serializes FD/IRQ operations and remove teardown. */
	bool removing;
	struct miscdevice misc;
	int irq;
	bool irq_enabled;
	bool has_extr;
	bool monitor_extr;
	struct work_struct subunit_work;
	atomic_t pending_subunit_mask;
	struct f3rp70_m3io_slot_state slots[F3RP70_BUS_MOD_COUNT];
	struct f3rp70_m3io_irq_counters counters;
	u16 errcnt_bus;
	u32 errcode_bus;
	unsigned int unexpected_irqs;
	unsigned int stray_lr_irqs;
	ktime_t stray_lr_last_time;
	unsigned int sram_bus_logs;
	unsigned int sram_subunit_logs;
	bool unexpected_logged;
};

void __f3rp70_m3io_driver_free(struct kref *ref);
int __f3rp70_m3io_publish(struct f3rp70_m3io *io);
void __f3rp70_m3io_unpublish(struct f3rp70_m3io *io);
void __f3rp70_m3io_irq_mask_line_locked(struct f3rp70_m3io *io);
extern const struct file_operations __f3rp70_m3io_chrdev_fops;

int __f3rp70_m3io_access_map_validate_err(int ret);
int __f3rp70_m3io_access_read_mod(struct f3rp70_m3io *io, unsigned int unit,
				  unsigned int slot,
				  struct f3rp70_bus_module_info *mod);
int __f3rp70_m3io_access_prepare_module(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					const struct f3rp70_bus_module_info *mod);
int __f3rp70_m3io_access_read_input(struct f3rp70_m3io *io, unsigned int unit,
				    unsigned int slot, unsigned int first,
				    unsigned int words, unsigned int max_words,
				    bool point, u16 *out);
int __f3rp70_m3io_access_read_output(struct f3rp70_m3io *io, unsigned int unit,
				     unsigned int slot, unsigned int position,
				     unsigned int words, unsigned int max_words,
				     bool contact_pos, u16 *out);
int __f3rp70_m3io_access_write_output(struct f3rp70_m3io *io, unsigned int unit,
				      unsigned int slot, unsigned int position,
				      unsigned int words, unsigned int max_words,
				      bool contact_pos, const u16 *data,
				      const u16 *mask);
int __f3rp70_m3io_access_write_output_point(struct f3rp70_m3io *io,
					    unsigned int unit,
					    unsigned int slot,
					    unsigned int position, u16 data);
int __f3rp70_m3io_access_read_mode(struct f3rp70_m3io *io, unsigned int unit,
				   unsigned int slot, unsigned int first,
				   unsigned int words, unsigned int max_words,
				   u16 *out);
int __f3rp70_m3io_access_write_mode(struct f3rp70_m3io *io, unsigned int unit,
				    unsigned int slot, unsigned int first,
				    unsigned int words, unsigned int max_words,
				    const u16 *data);
int __f3rp70_m3io_access_check_register(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					unsigned int width, unsigned int first,
					unsigned int count, bool buf_ok,
					struct f3rp70_bus_module_info *mod);
int __f3rp70_m3io_access_transfer_register(struct f3rp70_m3io *io,
					   const struct f3rp70_bus_module_info *mod,
					   unsigned int width,
					   unsigned int first,
					   unsigned int count, bool is_write,
					   void *buf);
int __f3rp70_m3io_access_read_register(struct f3rp70_m3io *io,
				       unsigned int unit, unsigned int slot,
				       unsigned int width, unsigned int first,
				       unsigned int count, void *buf);
int __f3rp70_m3io_access_write_register(struct f3rp70_m3io *io,
					unsigned int unit, unsigned int slot,
					unsigned int width, unsigned int first,
					unsigned int count, const void *buf);

int __f3rp70_m3io_irq_configure(struct f3rp70_m3io *io,
				enum f3rp70_m3io_reg_action action,
				const struct m3io_notify_irq *req);
void __f3rp70_m3io_irq_stop(struct f3rp70_m3io *io);
void __f3rp70_m3io_irq_subunit_work(struct work_struct *work);
irqreturn_t __f3rp70_m3io_irq_thread(int irq, void *context);

bool __f3rp70_m3io_dma_is_cmd(unsigned int cmd);
long __f3rp70_m3io_dma_ioctl(struct f3rp70_m3io *io, unsigned int cmd,
			     unsigned long arg);

#endif
