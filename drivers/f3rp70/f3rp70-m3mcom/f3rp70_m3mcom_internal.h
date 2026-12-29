/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3MCOM_INTERNAL_H
#define F3RP70_M3MCOM_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/sched.h>
#include <linux/wait.h>

#include "f3rp70_bus.h"
#include "f3rp70_m3cpu.h"
#include "f3rp70_m3dev.h"
#include "f3rp70_m3io.h"
#include "f3rp70_m3mcom_cmd.h"
#include "f3rp70_m3mcom_dev.h"
#include "f3rp70_m3mcom_uapi.h"

/* Verify 4.14 /dev/m3mcom ioctl numbers and custom errno contract. */
static_assert(M3MCOM_SERVER_START == 0x40044303U);
static_assert(M3MCOM_SERVER_MS_START == 0x40044304U);
static_assert(F3RP70_M3MCOM_ERR_INVALID_FUNC == 177);

#define F3RP70_M3MCOM_DEFAULT_TICKS	10
/* Cap polling period at 60 s in both ms mode and jiffies mode to prevent stalls. */
#define F3RP70_M3MCOM_MAX_PERIOD_SEC	60
#define F3RP70_M3MCOM_MAX_PERIOD_MS	(F3RP70_M3MCOM_MAX_PERIOD_SEC * 1000)

struct f3rp70_m3mcom {
	/*
	 * Lock order: srv->lock (start/period/proc snapshot only; never held
	 * across Level 1/2 calls or sleep) -> Level 2 -> Level 1.
	 *
	 * Thread ownership: once mcmdsrvThread is running, bus/m3cpu/m3dev/m3io
	 * handles, poll_idx, req_buf, res_buf, and cmd_work are accessed solely
	 * by mcmdsrvThread without holding srv->lock, and released only after
	 * kthread_stop() joins in driver_exit().
	 */
	struct mutex lock;
	wait_queue_head_t start_wq;
	struct task_struct *thread;
	struct miscdevice misc;
	struct proc_dir_entry *proc_entry;
	struct f3rp70_bus *bus;
	struct f3rp70_m3cpu *m3cpu;
	struct f3rp70_m3dev *m3dev;
	struct f3rp70_m3io *m3io;
	bool started;
	bool ms_mode;
	bool table_dirty;
	int ticks;
	u32 period_gen;
	unsigned int tbl_num;
	unsigned int poll_idx;
	u32 last_iot_gen;
	struct f3rp70_m3mcom_poll_entry poll_tbl[F3RP70_M3MCOM_POLL_MAX];
	u8 req_buf[F3RP70_M3MCOM_FRAME_MAX];
	u8 res_buf[F3RP70_M3MCOM_FRAME_MAX];
	struct f3rp70_m3mcom_cmd_work cmd_work;
};

extern const struct file_operations __f3rp70_m3mcom_chrdev_fops;
extern const struct proc_ops __f3rp70_m3mcom_chrdev_proc_ops;
extern const struct f3rp70_m3mcom_ops __f3rp70_m3mcom_ops;

int __f3rp70_m3mcom_driver_clamp_period(int period, bool ms_mode);
void __f3rp70_m3mcom_driver_sync_ticks_locked(int period, bool ms_mode);

void __f3rp70_m3mcom_ops_drop_bus_on_enodev(struct f3rp70_m3mcom *srv, int ret);
void __f3rp70_m3mcom_ops_release(struct f3rp70_m3mcom *srv);
int __f3rp70_m3mcom_ops_send_mcom_event(struct f3rp70_m3mcom *srv,
					unsigned int slot, u16 req_id);

int __f3rp70_m3mcom_server_build_table(struct f3rp70_m3mcom *srv);
int __f3rp70_m3mcom_server_thread(void *data);

#endif
