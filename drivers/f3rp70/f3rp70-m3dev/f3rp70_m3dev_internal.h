/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3DEV_INTERNAL_H
#define F3RP70_M3DEV_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>

#include "f3rp70_bus.h"
#include "f3rp70_sram.h"
#include "f3rp70_m3dev.h"
#include "f3rp70_m3dev_link.h"
#include "f3rp70_m3dev_shared.h"
#include "f3rp70_m3dev_table.h"
#include "f3rp70_m3dev_uapi.h"

static_assert(sizeof(struct m3dev_intnl_set_config) == 12);
static_assert(sizeof(struct m3dev_intnl_get_config) == 16);
static_assert(sizeof(struct m3dev_data) == (sizeof(void *) == 4 ? 12 : 16));
static_assert(sizeof(struct m3dev_com_data_config) == 16);
static_assert(sizeof(struct m3dev_com_config) == 32);
static_assert(sizeof(struct m3dev_link_config) == 32);
static_assert(F3RP70_M3DEV_SHARED_SLOTS == F3RP70_BUS_CPU_SLOTS);
static_assert(F3RP70_M3DEV_LINK_SYSTEM_COUNT == F3RP70_M3DEV_LINK_SYSTEMS);
static_assert(F3RP70_M3DEV_SRAM_LIMIT <= F3RP70_SRAM_USER_SIZE);
static_assert(F3RP70_M3DEV_COM_MAX_RELAY_WORDS + F3RP70_M3DEV_COM_MAX_REGS ==
	      F3RP70_M3DEV_EXCOM_BASE_WORD);
static_assert(F3RP70_M3DEV_EXCOM_BASE_WORD +
	      F3RP70_M3DEV_EXCOM_MAX_RELAYS / F3RP70_M3DEV_WORD_BITS +
	      F3RP70_M3DEV_EXCOM_MAX_REGS == F3RP70_BUS_CPU_CRA_WORDS);

enum f3rp70_m3dev_limit_kind {
	F3RP70_M3DEV_LIMIT_INTNL_REL,
	F3RP70_M3DEV_LIMIT_INTNL_REL_B,
	F3RP70_M3DEV_LIMIT_INTNL_REG,
	F3RP70_M3DEV_LIMIT_COM_REL,
	F3RP70_M3DEV_LIMIT_COM_REL_B,
	F3RP70_M3DEV_LIMIT_COM_REG,
	F3RP70_M3DEV_LIMIT_LINK_REL,
	F3RP70_M3DEV_LIMIT_LINK_REL_B,
	F3RP70_M3DEV_LIMIT_LINK_REG,
};

struct f3rp70_m3dev {
	/* Serializes table layout, RAM buffers, SRAM/bus handles, and R/W ops. */
	struct mutex lock;
	struct kref ref;
	bool live;
	struct miscdevice misc;
	struct f3rp70_m3dev_table_layout layout;
	struct f3rp70_m3dev_table_io io;
	struct f3rp70_m3dev_shared_layout shared_layout;
	struct f3rp70_m3dev_shared_io shared_io;
	struct f3rp70_m3dev_link_layout link_layout;
	u8 *ram_relay;
	u8 *ram_reg;
	u8 *link_relay;
	u8 *link_reg;
	struct f3rp70_sram *sram;
	struct f3rp70_bus *bus;
};

extern const struct file_operations __f3rp70_m3dev_chrdev_fops;

void __f3rp70_m3dev_driver_free(struct kref *ref);
int __f3rp70_m3dev_publish(struct f3rp70_m3dev *dev);
void __f3rp70_m3dev_unpublish(struct f3rp70_m3dev *dev);

int __f3rp70_m3dev_driver_set_config(struct f3rp70_m3dev *dev, u32 location,
				     u32 relay_bits, u32 register_words);
int __f3rp70_m3dev_driver_get_config(struct f3rp70_m3dev *dev,
				     struct m3dev_intnl_get_config *out);
int __f3rp70_m3dev_driver_set_com_config(struct f3rp70_m3dev *dev,
					 const struct m3dev_com_config *cfg);
int __f3rp70_m3dev_driver_get_com_config(struct f3rp70_m3dev *dev,
					 struct m3dev_com_config *out);
int __f3rp70_m3dev_driver_set_link_config(struct f3rp70_m3dev *dev,
					  const struct m3dev_link_config *cfg);
int __f3rp70_m3dev_driver_get_link_config(struct f3rp70_m3dev *dev,
					  struct m3dev_link_config *out);
int __f3rp70_m3dev_driver_max_num(struct f3rp70_m3dev *dev,
				  enum f3rp70_m3dev_limit_kind kind,
				  size_t *max_num);

#endif
