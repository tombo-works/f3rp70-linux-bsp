// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/kstrtox.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/param.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#include "f3rp70_m3mcom_internal.h"

/* Serializes f3rp70_m3mcom_driver_instance lifetime vs sysfs ticks_set(). */
static DEFINE_MUTEX(f3rp70_m3mcom_driver_lock);
static struct f3rp70_m3mcom *f3rp70_m3mcom_driver_instance;
static int f3rp70_m3mcom_driver_ticks = F3RP70_M3MCOM_DEFAULT_TICKS;

int __f3rp70_m3mcom_driver_clamp_period(int period, bool ms_mode)
{
	int max_period = ms_mode ? F3RP70_M3MCOM_MAX_PERIOD_MS :
				   (F3RP70_M3MCOM_MAX_PERIOD_SEC * HZ);

	if (period < 1)
		return 1;
	if (period > max_period)
		return max_period;
	return period;
}

/* Caller must hold srv->lock. */
void __f3rp70_m3mcom_driver_sync_ticks_locked(int period, bool ms_mode)
{
	WRITE_ONCE(f3rp70_m3mcom_driver_ticks,
		   __f3rp70_m3mcom_driver_clamp_period(period, ms_mode));
}

static int f3rp70_m3mcom_driver_ticks_set(const char *val,
					  const struct kernel_param *kp)
{
	struct f3rp70_m3mcom *srv;
	int period, ret;

	(void)kp;
	ret = kstrtoint(val, 0, &period);
	if (ret)
		return ret;

	/* Lock order: driver_lock -> srv->lock (never taken in reverse). */
	mutex_lock(&f3rp70_m3mcom_driver_lock);
	srv = f3rp70_m3mcom_driver_instance;
	if (srv) {
		mutex_lock(&srv->lock);
		period = __f3rp70_m3mcom_driver_clamp_period(period,
							     srv->ms_mode);
		srv->ticks = period;
		WRITE_ONCE(f3rp70_m3mcom_driver_ticks, period);
		mutex_unlock(&srv->lock);
	} else {
		period = __f3rp70_m3mcom_driver_clamp_period(period, false);
		WRITE_ONCE(f3rp70_m3mcom_driver_ticks, period);
	}
	mutex_unlock(&f3rp70_m3mcom_driver_lock);
	return 0;
}

static int f3rp70_m3mcom_driver_ticks_get(char *buf,
					  const struct kernel_param *kp)
{
	int val = READ_ONCE(f3rp70_m3mcom_driver_ticks);

	(void)kp;
	return sysfs_emit(buf, "%d\n", val);
}

static const struct kernel_param_ops f3rp70_m3mcom_driver_ticks_ops = {
	.set = f3rp70_m3mcom_driver_ticks_set,
	.get = f3rp70_m3mcom_driver_ticks_get,
};

module_param_cb(ticks4mcmdsrv, &f3rp70_m3mcom_driver_ticks_ops,
		&f3rp70_m3mcom_driver_ticks, 0644);
MODULE_PARM_DESC(ticks4mcmdsrv, "mcmd server polling cycle (1..60s in ticks or ms)");

static int __init f3rp70_m3mcom_driver_init(void)
{
	struct f3rp70_m3mcom *srv;
	unsigned int init_entries;
	int init_ticks;
	int ret;

	srv = kzalloc(sizeof(*srv), GFP_KERNEL);
	if (!srv)
		return -ENOMEM;

	mutex_init(&srv->lock);
	init_waitqueue_head(&srv->start_wq);
	init_ticks = READ_ONCE(f3rp70_m3mcom_driver_ticks);
	srv->ticks = __f3rp70_m3mcom_driver_clamp_period(init_ticks, false);
	WRITE_ONCE(f3rp70_m3mcom_driver_ticks, srv->ticks);
	__f3rp70_m3mcom_ops_init(srv);

	ret = f3rp70_bus_get_active(&srv->bus);
	if (ret) {
		pr_err("f3rp70-m3mcom: f3rp70-bus unavailable: %d\n", ret);
		goto err_free;
	}

	/* Acquire Level 2 handles opportunistically; ops retry if absent. */
	f3rp70_m3cpu_get_active(&srv->m3cpu);
	f3rp70_m3dev_get_active(&srv->m3dev);
	f3rp70_m3io_get_active(&srv->m3io);

	ret = __f3rp70_m3mcom_server_build_table(srv);
	if (ret) {
		pr_err("f3rp70-m3mcom: polling table init failed: %d\n", ret);
		goto err_release_handles;
	}

	/*
	 * Create kthread and /proc before misc_register() so init failure can
	 * never tear down srv while userspace holds an open /dev/m3mcom FD.
	 */
	srv->thread = kthread_create(__f3rp70_m3mcom_server_thread, srv,
				     "mcmdsrvThread");
	if (IS_ERR(srv->thread)) {
		ret = PTR_ERR(srv->thread);
		srv->thread = NULL;
		goto err_release_handles;
	}

	srv->proc_entry = proc_create_data("m3mcom", 0444, NULL,
					   &__f3rp70_m3mcom_chrdev_proc_ops,
					   srv);
	if (!srv->proc_entry) {
		ret = -ENOMEM;
		goto err_stop_thread;
	}

	srv->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3mcom",
		.fops = &__f3rp70_m3mcom_chrdev_fops,
		.mode = 0666,
	};

	/*
	 * Publish instance before misc_register() so sysfs ticks4mcmdsrv
	 * updates and ioctl mode switches serialize cleanly from the first FD.
	 */
	mutex_lock(&f3rp70_m3mcom_driver_lock);
	mutex_lock(&srv->lock);
	init_ticks = READ_ONCE(f3rp70_m3mcom_driver_ticks);
	srv->ticks = __f3rp70_m3mcom_driver_clamp_period(init_ticks,
							 srv->ms_mode);
	WRITE_ONCE(f3rp70_m3mcom_driver_ticks, srv->ticks);
	init_entries = srv->tbl_num;
	mutex_unlock(&srv->lock);
	f3rp70_m3mcom_driver_instance = srv;
	mutex_unlock(&f3rp70_m3mcom_driver_lock);

	ret = misc_register(&srv->misc);
	if (ret)
		goto err_clear_instance;

	wake_up_process(srv->thread);

	dev_info(srv->misc.this_device, "ready; minor=%d entries=%u\n",
		 srv->misc.minor, init_entries);
	return 0;

err_clear_instance:
	mutex_lock(&f3rp70_m3mcom_driver_lock);
	if (f3rp70_m3mcom_driver_instance == srv)
		f3rp70_m3mcom_driver_instance = NULL;
	mutex_unlock(&f3rp70_m3mcom_driver_lock);
	proc_remove(srv->proc_entry);
err_stop_thread:
	kthread_stop(srv->thread);
	srv->thread = NULL;
err_release_handles:
	__f3rp70_m3mcom_ops_release(srv);
err_free:
	mutex_destroy(&srv->lock);
	kfree(srv);
	return ret;
}

static void __exit f3rp70_m3mcom_driver_exit(void)
{
	struct f3rp70_m3mcom *srv;

	mutex_lock(&f3rp70_m3mcom_driver_lock);
	srv = f3rp70_m3mcom_driver_instance;
	f3rp70_m3mcom_driver_instance = NULL;
	mutex_unlock(&f3rp70_m3mcom_driver_lock);
	if (!srv)
		return;

	misc_deregister(&srv->misc);
	proc_remove(srv->proc_entry);
	if (srv->thread) {
		/* kthread_stop wakes wait_event_idle / hrtimeout and joins safely. */
		kthread_stop(srv->thread);
		srv->thread = NULL;
	}
	__f3rp70_m3mcom_ops_release(srv);
	mutex_destroy(&srv->lock);
	kfree(srv);
	pr_info("f3rp70-m3mcom: removed\n");
}

#ifdef MODULE
module_init(f3rp70_m3mcom_driver_init);
#else
/* Defer until Level 1/2 platform drivers and deferred probes finish binding. */
late_initcall_sync(f3rp70_m3mcom_driver_init);
#endif
module_exit(f3rp70_m3mcom_driver_exit);

MODULE_DESCRIPTION("F3RP70 M3 M-command communication server driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
