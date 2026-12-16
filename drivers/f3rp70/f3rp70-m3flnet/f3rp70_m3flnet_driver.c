// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>

#include "f3rp70_m3flnet_internal.h"

static struct f3rp70_m3flnet *f3rp70_m3flnet_driver_instance;

static int __init f3rp70_m3flnet_driver_init(void)
{
	struct f3rp70_m3flnet *flnet;
	int ret;

	flnet = kzalloc(sizeof(*flnet), GFP_KERNEL);
	if (!flnet)
		return -ENOMEM;

	mutex_init(&flnet->op_lock);
	mutex_init(&flnet->status_lock);
	init_waitqueue_head(&flnet->start_wq);
	flnet->ticks = F3RP70_M3FLNET_DEFAULT_TICKS;

	ret = f3rp70_bus_get_active(&flnet->bus);
	if (ret) {
		pr_err("f3rp70-m3flnet: f3rp70-bus unavailable: %d\n", ret);
		goto err_free;
	}

	ret = __f3rp70_m3flnet_io_flc_zero(flnet);
	if (ret) {
		pr_err("f3rp70-m3flnet: FLC DPRAM zero failed: %d\n", ret);
		goto err_put_handles;
	}

	/* Acquire Level 2 m3dev handle opportunistically; ops retry if absent. */
	(void)f3rp70_m3dev_get_active(&flnet->m3dev);

	flnet->thread = kthread_create(__f3rp70_m3flnet_refresh_thread, flnet,
				       "m3linkrfrsThread");
	if (IS_ERR(flnet->thread)) {
		ret = PTR_ERR(flnet->thread);
		flnet->thread = NULL;
		goto err_put_handles;
	}

	flnet->proc_entry = proc_create_data("m3flnet", 0444, NULL,
					     &__f3rp70_m3flnet_proc_ops, flnet);
	if (!flnet->proc_entry) {
		ret = -ENOMEM;
		goto err_stop_thread;
	}

	flnet->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3flnet",
		.fops = &__f3rp70_m3flnet_chrdev_fops,
		.mode = 0666,
	};
	ret = misc_register(&flnet->misc);
	if (ret)
		goto err_remove_proc;

	WRITE_ONCE(f3rp70_m3flnet_driver_instance, flnet);
	wake_up_process(flnet->thread);

	dev_info(flnet->misc.this_device, "ready; minor=%d flc_bytes=%u\n",
		 flnet->misc.minor, F3RP70_M3FLNET_FLC_SIZE);
	return 0;

err_remove_proc:
	proc_remove(flnet->proc_entry);
err_stop_thread:
	kthread_stop(flnet->thread);
	flnet->thread = NULL;
err_put_handles:
	if (flnet->m3dev) {
		f3rp70_m3dev_put(flnet->m3dev);
		flnet->m3dev = NULL;
	}
	if (flnet->bus) {
		f3rp70_bus_put(flnet->bus);
		flnet->bus = NULL;
	}
err_free:
	mutex_destroy(&flnet->status_lock);
	mutex_destroy(&flnet->op_lock);
	kfree(flnet);
	return ret;
}

static void __exit f3rp70_m3flnet_driver_exit(void)
{
	struct f3rp70_m3flnet *flnet =
		READ_ONCE(f3rp70_m3flnet_driver_instance);

	if (!flnet)
		return;
	WRITE_ONCE(f3rp70_m3flnet_driver_instance, NULL);

	/*
	 * Teardown in strict reverse order (fixes legacy 4.14 double
	 * misc_deregister and kthread UAF on unmapped FLC/flinf).
	 */
	misc_deregister(&flnet->misc);
	proc_remove(flnet->proc_entry);
	if (flnet->thread) {
		kthread_stop(flnet->thread);
		flnet->thread = NULL;
	}
	if (flnet->m3dev) {
		f3rp70_m3dev_put(flnet->m3dev);
		flnet->m3dev = NULL;
	}
	if (flnet->bus) {
		f3rp70_bus_put(flnet->bus);
		flnet->bus = NULL;
	}
	mutex_destroy(&flnet->status_lock);
	mutex_destroy(&flnet->op_lock);
	kfree(flnet);
	pr_info("f3rp70-m3flnet: removed\n");
}

#ifdef MODULE
module_init(f3rp70_m3flnet_driver_init);
#else
/* Defer until Level 1/2 platform drivers and deferred probes finish binding. */
late_initcall_sync(f3rp70_m3flnet_driver_init);
#endif
module_exit(f3rp70_m3flnet_driver_exit);

MODULE_DESCRIPTION("F3RP70 M3 FL-net communication server driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
