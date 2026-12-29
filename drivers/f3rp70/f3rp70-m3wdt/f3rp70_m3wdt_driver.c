// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/jiffies.h>
#include <linux/kref.h>
#include <linux/limits.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>

#include "f3rp70_m3wdt_internal.h"

void __f3rp70_m3wdt_driver_free(struct kref *ref)
{
	struct f3rp70_m3wdt *wdt = container_of(ref, struct f3rp70_m3wdt, ref);

	if (wdt->bus)
		f3rp70_bus_put(wdt->bus);
	put_device(wdt->dev);
	mutex_destroy(&wdt->op_lock);
	kfree(wdt);
}

void __f3rp70_m3wdt_driver_arm_timer(struct f3rp70_m3wdt *wdt)
{
	mod_timer(&wdt->timer, jiffies + msecs_to_jiffies(F3RP70_M3WDT_POLL_MS));
}

static void f3rp70_m3wdt_driver_clear_pid(struct f3rp70_m3wdt *wdt)
{
	struct pid *old_pid;
	unsigned long flags;

	spin_lock_irqsave(&wdt->lock, flags);
	old_pid = wdt->pid;
	wdt->pid = NULL;
	spin_unlock_irqrestore(&wdt->lock, flags);
	if (old_pid)
		put_pid(old_pid);
}

void __f3rp70_m3wdt_driver_stop_timer(struct f3rp70_m3wdt *wdt)
{
	timer_delete_sync(&wdt->timer);
	f3rp70_m3wdt_driver_clear_pid(wdt);
}

static void f3rp70_m3wdt_driver_timer_cb(struct timer_list *t)
{
	struct f3rp70_m3wdt *wdt = from_timer(wdt, t, timer);
	struct pid *target = NULL;
	unsigned long flags;
	ktime_t now;
	s64 delta_ms;
	unsigned int elapsed_ms = 0;
	bool expired;
	bool keep_running;
	bool hw_mode;

	spin_lock_irqsave(&wdt->lock, flags);
	now = ktime_get_raw();
	delta_ms = ktime_ms_delta(now, wdt->last_ktime);
	if (delta_ms > 0) {
		elapsed_ms = delta_ms > (s64)UINT_MAX ? UINT_MAX :
			     (unsigned int)delta_ms;
		/*
		 * Advance baseline by the consumed whole milliseconds only so
		 * sub-millisecond remainders carry over without drift.
		 */
		wdt->last_ktime = ktime_add_ms(wdt->last_ktime, elapsed_ms);
	}
	hw_mode = f3rp70_m3wdt_state_is_hw(wdt->state.mode);
	expired = f3rp70_m3wdt_state_tick(&wdt->state, elapsed_ms);
	keep_running = wdt->state.running && !wdt->state.expired &&
		       !wdt->removing;
	if (hw_mode) {
		if (!expired && keep_running) {
			f3rp70_bus_wdt_kick(wdt->bus);
			__f3rp70_m3wdt_driver_arm_timer(wdt);
		}
	} else if (expired) {
		target = wdt->pid;
		wdt->pid = NULL;
	} else if (keep_running) {
		__f3rp70_m3wdt_driver_arm_timer(wdt);
	}
	spin_unlock_irqrestore(&wdt->lock, flags);

	if (target) {
		/* priv = 1 delivers a kernel-privileged SIGTERM regardless of credentials. */
		kill_pid(target, SIGTERM, 1);
		put_pid(target);
	}
}

static int f3rp70_m3wdt_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3wdt *wdt;
	int ret;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "bus parent missing\n");

	wdt = kzalloc(sizeof(*wdt), GFP_KERNEL);
	if (!wdt)
		return -ENOMEM;

	wdt->dev = get_device(dev);
	kref_init(&wdt->ref);
	mutex_init(&wdt->op_lock);
	spin_lock_init(&wdt->lock);
	f3rp70_m3wdt_state_init(&wdt->state);
	timer_setup(&wdt->timer, f3rp70_m3wdt_driver_timer_cb, 0);

	ret = f3rp70_bus_get(dev->parent, &wdt->bus);
	if (ret)
		goto err_put;

	/* Ensure hardware WDT is stopped at probe time. */
	ret = f3rp70_bus_wdt_stop(wdt->bus);
	if (ret)
		goto err_put;

	platform_set_drvdata(pdev, wdt);
	wdt->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3wdt",
		.fops = &__f3rp70_m3wdt_chrdev_fops,
		.parent = dev,
		.mode = 0666,
	};
	ret = misc_register(&wdt->misc);
	if (ret)
		goto err_clear;

	dev_info(dev, "ready (RESET/HALT/SIGTERM); minor=%d\n",
		 wdt->misc.minor);
	return 0;

err_clear:
	platform_set_drvdata(pdev, NULL);
err_put:
	kref_put(&wdt->ref, __f3rp70_m3wdt_driver_free);
	return dev_err_probe(dev, ret, "m3wdt probe failed\n");
}

static void f3rp70_m3wdt_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3wdt *wdt = platform_get_drvdata(pdev);
	unsigned long flags;

	misc_deregister(&wdt->misc);
	mutex_lock(&wdt->op_lock);
	spin_lock_irqsave(&wdt->lock, flags);
	wdt->removing = true;
	wdt->state.running = false;
	wdt->state.expired = false;
	wdt->state.remaining_ms = 0;
	f3rp70_bus_wdt_stop(wdt->bus);
	spin_unlock_irqrestore(&wdt->lock, flags);
	timer_shutdown_sync(&wdt->timer);
	f3rp70_m3wdt_driver_clear_pid(wdt);
	mutex_unlock(&wdt->op_lock);
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&wdt->ref, __f3rp70_m3wdt_driver_free);
}

static struct platform_driver f3rp70_m3wdt_driver = {
	.probe = f3rp70_m3wdt_driver_probe,
	.remove = f3rp70_m3wdt_driver_remove,
	.driver = {
		.name = "f3rp70-m3wdt",
	},
};
module_platform_driver(f3rp70_m3wdt_driver);

MODULE_DESCRIPTION("F3RP70 M3 watchdog (RESET/HALT/SIGTERM) driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
