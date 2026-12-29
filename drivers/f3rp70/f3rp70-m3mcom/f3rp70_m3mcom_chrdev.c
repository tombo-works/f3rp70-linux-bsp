// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

#include "f3rp70_m3mcom_internal.h"

static struct f3rp70_m3mcom *f3rp70_m3mcom_chrdev_from_file(struct file *file)
{
	return container_of(file->private_data, struct f3rp70_m3mcom, misc);
}

static long f3rp70_m3mcom_chrdev_ioctl(struct file *file, unsigned int cmd,
				       unsigned long arg)
{
	struct f3rp70_m3mcom *srv = f3rp70_m3mcom_chrdev_from_file(file);
	int period;

	switch (cmd) {
	case M3MCOM_SERVER_START:
	case M3MCOM_SERVER_MS_START: {
		bool ms_mode = (cmd == M3MCOM_SERVER_MS_START);
		bool wake = false;

		if (copy_from_user(&period, (const void __user *)arg,
				   sizeof(period)))
			return -EFAULT;
		period = __f3rp70_m3mcom_driver_clamp_period(period, ms_mode);

		/*
		 * Update ticks/mode even on repeat start calls (matching 4.14
		 * f3rp7x_mcom.c ticks4mcmdsrv update and f3rp70-m3flnet).
		 * Bump period_gen and wake the kthread when the period/mode
		 * actually changes so shortening a long sleep takes effect
		 * immediately.
		 */
		mutex_lock(&srv->lock);
		if (srv->ticks != period || srv->ms_mode != ms_mode) {
			srv->ticks = period;
			srv->ms_mode = ms_mode;
			WRITE_ONCE(srv->period_gen, srv->period_gen + 1U);
			wake = true;
		}
		__f3rp70_m3mcom_driver_sync_ticks_locked(period, ms_mode);
		if (!srv->started) {
			WRITE_ONCE(srv->started, true);
			wake = true;
		}
		mutex_unlock(&srv->lock);
		if (wake)
			wake_up(&srv->start_wq);
		return 0;
	}

	default:
		return -F3RP70_M3MCOM_ERR_INVALID_FUNC;
	}
}

const struct file_operations __f3rp70_m3mcom_chrdev_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = f3rp70_m3mcom_chrdev_ioctl,
	.llseek = noop_llseek,
};

static int f3rp70_m3mcom_chrdev_proc_show(struct seq_file *m, void *v)
{
	struct f3rp70_m3mcom *srv = m->private;
	unsigned int i;

	mutex_lock(&srv->lock);
	seq_puts(m, "[Mcmd Polling Table]\n");
	seq_printf(m, "Table Num = %u\n", srv->tbl_num);
	seq_puts(m, "POS   MInfo  Type   ReqFadr    ResFadr    ReqAadr    ResAadr    ReqSiz ResSiz\n");
	for (i = 0; i < srv->tbl_num; i++) {
		const struct f3rp70_m3mcom_poll_entry *e = &srv->poll_tbl[i];

		seq_printf(m,
			   "U%01uS%02u 0x%04X 0x%04X 0x%08X 0x%08X 0x%08X 0x%08X 0x%04X 0x%04X\n",
			   e->unit, e->slot, e->module_info, e->type,
			   e->proc_req_flag, e->proc_res_flag,
			   e->proc_req_area, e->proc_res_area,
			   e->req_size, e->res_size);
	}
	mutex_unlock(&srv->lock);
	return 0;
}

static int f3rp70_m3mcom_chrdev_proc_open(struct inode *inode,
					  struct file *file)
{
	return single_open(file, f3rp70_m3mcom_chrdev_proc_show,
			   pde_data(inode));
}

const struct proc_ops __f3rp70_m3mcom_chrdev_proc_ops = {
	.proc_open = f3rp70_m3mcom_chrdev_proc_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};
