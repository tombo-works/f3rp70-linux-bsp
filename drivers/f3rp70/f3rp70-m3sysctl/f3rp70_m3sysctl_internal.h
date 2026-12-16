/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3SYSCTL_INTERNAL_H
#define F3RP70_M3SYSCTL_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/kref.h>
#include <linux/leds.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/proc_fs.h>
#include <linux/types.h>
#include <linux/workqueue.h>

#include "f3rp70_m3sysctl_uapi.h"
#include "f3rp70_sram.h"
#include "f3rp70_syshw.h"

static_assert(M3SC_LOG_MSG_SIZE == F3RP70_SRAM_LOG_MESSAGE_SIZE,
	      "UAPI log message size must match f3rp70-sram");

#define F3RP70_M3SYSCTL_SD_SLOT_COUNT	2
#define F3RP70_M3SYSCTL_BRM_ROW_WORDS	4U

static_assert(F3RP70_SYSHW_BRM_WORDS % F3RP70_M3SYSCTL_BRM_ROW_WORDS == 0,
	      "BRM word count must be a multiple of dump row width");

struct f3rp70_m3sysctl_led {
	struct led_classdev cdev;
	struct f3rp70_syshw *owner;
	struct device *dev;
	enum f3rp70_syshw_led_id id;
};

struct f3rp70_m3sysctl_sd_slot {
	struct device_node *controller;
	bool sample_valid;
	bool registered;
};

struct f3rp70_m3sysctl_priv {
	struct device *dev;
	struct device *api;
	struct f3rp70_syshw *owner;
	struct f3rp70_sram *sram;
	/* Protects SD slot samples and polling state shared with delayed work. */
	struct mutex lock;
	/* Serializes file open/ioctl against remove and owner teardown. */
	struct mutex lifetime_lock;
	struct kref ref;
	bool removing;
	struct miscdevice misc;
	struct proc_dir_entry *proc_entry;
	struct f3rp70_m3sysctl_led leds[F3RP70_SYSHW_LED_COUNT];
	unsigned int leds_registered;
	struct delayed_work sd_work;
	struct f3rp70_m3sysctl_sd_slot sd_slots[F3RP70_M3SYSCTL_SD_SLOT_COUNT];
	bool sd_polling;
};

void __f3rp70_m3sysctl_driver_priv_free(struct kref *ref);
void __f3rp70_m3sysctl_log_register(struct f3rp70_m3sysctl_priv *priv);
void __f3rp70_m3sysctl_log_unregister(struct f3rp70_m3sysctl_priv *priv);
int __f3rp70_m3sysctl_led_register(struct f3rp70_m3sysctl_priv *priv);
void __f3rp70_m3sysctl_led_unregister(struct f3rp70_m3sysctl_priv *priv);
int __f3rp70_m3sysctl_led_update(struct f3rp70_m3sysctl_priv *priv, u32 mask, u32 values);
int __f3rp70_m3sysctl_sd_polling_targets_acquire(struct f3rp70_m3sysctl_priv *priv);
void __f3rp70_m3sysctl_sd_polling_targets_release(struct f3rp70_m3sysctl_priv *priv);
void __f3rp70_m3sysctl_sd_card_registration_polling(struct work_struct *work);
extern const struct file_operations __f3rp70_m3sysctl_chrdev_fops;

#endif
