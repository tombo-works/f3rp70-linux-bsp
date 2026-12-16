// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#include "f3rp70_m3sysctl_internal.h"
#include "f3rp70_sram.h"

struct f3rp70_m3sysctl_log_file {
	char *buffer;
	size_t length;
};

static int f3rp70_m3sysctl_log_proc_open(struct inode *inode, struct file *file)
{
	struct f3rp70_m3sysctl_priv *priv = pde_data(inode);
	struct f3rp70_m3sysctl_log_file *log_file;
	char *scratch;
	bool unavailable;
	int ret;

	/* Reject early before allocating the snapshot buffer when SRAM is absent. */
	mutex_lock(&priv->lifetime_lock);
	unavailable = priv->removing || !priv->sram;
	mutex_unlock(&priv->lifetime_lock);
	if (unavailable)
		return -ENODEV;

	log_file = kzalloc(sizeof(*log_file), GFP_KERNEL);
	if (!log_file)
		return -ENOMEM;

	scratch = kvzalloc(F3RP70_SRAM_LOG_RENDER_CAPACITY, GFP_KERNEL);
	if (!scratch) {
		ret = -ENOMEM;
		goto err_free_log_file;
	}

	mutex_lock(&priv->lifetime_lock);
	if (priv->removing || !priv->sram)
		ret = -ENODEV;
	else
		ret = f3rp70_sram_log_read(priv->sram, scratch,
					   F3RP70_SRAM_LOG_RENDER_CAPACITY,
					   &log_file->length);
	mutex_unlock(&priv->lifetime_lock);
	if (ret)
		goto err_free_scratch;

	/* Shrink to actual rendered length so open FDs do not pin 512 KiB each. */
	if (log_file->length) {
		log_file->buffer = kvmalloc(log_file->length, GFP_KERNEL);
		if (!log_file->buffer) {
			ret = -ENOMEM;
			goto err_free_scratch;
		}
		memcpy(log_file->buffer, scratch, log_file->length);
	}
	kvfree(scratch);
	file->private_data = log_file;
	return 0;

err_free_scratch:
	kvfree(scratch);
err_free_log_file:
	kfree(log_file);
	return ret;
}

static ssize_t f3rp70_m3sysctl_log_proc_read(struct file *file, char __user *user_buffer,
					     size_t count, loff_t *position)
{
	struct f3rp70_m3sysctl_log_file *log_file = file->private_data;

	return simple_read_from_buffer(user_buffer, count, position,
				       log_file->buffer, log_file->length);
}

static loff_t f3rp70_m3sysctl_log_proc_lseek(struct file *file, loff_t offset, int whence)
{
	struct f3rp70_m3sysctl_log_file *log_file = file->private_data;

	return fixed_size_llseek(file, offset, whence, log_file->length);
}

static int f3rp70_m3sysctl_log_proc_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3sysctl_log_file *log_file = file->private_data;

	kvfree(log_file->buffer);
	kfree(log_file);
	return 0;
}

static const struct proc_ops f3rp70_m3sysctl_log_proc_ops = {
	.proc_open = f3rp70_m3sysctl_log_proc_open,
	.proc_read = f3rp70_m3sysctl_log_proc_read,
	.proc_lseek = f3rp70_m3sysctl_log_proc_lseek,
	.proc_release = f3rp70_m3sysctl_log_proc_release,
};

void __f3rp70_m3sysctl_log_register(struct f3rp70_m3sysctl_priv *priv)
{
	priv->proc_entry = proc_create_data("m3log", 0444, NULL,
					    &f3rp70_m3sysctl_log_proc_ops, priv);
	if (!priv->proc_entry)
		dev_warn(priv->dev, "Failed to create /proc/m3log entry\n");
}

void __f3rp70_m3sysctl_log_unregister(struct f3rp70_m3sysctl_priv *priv)
{
	if (priv->proc_entry) {
		remove_proc_entry("m3log", NULL);
		priv->proc_entry = NULL;
	}
}
