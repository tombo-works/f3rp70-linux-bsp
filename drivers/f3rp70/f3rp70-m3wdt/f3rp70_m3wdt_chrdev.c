// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#include "f3rp70_m3wdt_internal.h"

static struct f3rp70_m3wdt *f3rp70_m3wdt_chrdev_from_file(struct file *file)
{
	return container_of(file->private_data, struct f3rp70_m3wdt, misc);
}

static int f3rp70_m3wdt_chrdev_open(struct inode *inode, struct file *file)
{
	struct f3rp70_m3wdt *wdt = f3rp70_m3wdt_chrdev_from_file(file);
	unsigned long flags;
	bool stop_timer = false;
	int ret;

	mutex_lock(&wdt->op_lock);
	spin_lock_irqsave(&wdt->lock, flags);
	if (wdt->removing) {
		ret = -ENODEV;
	} else {
		ret = f3rp70_m3wdt_state_open(&wdt->state, &stop_timer);
		if (!ret) {
			kref_get(&wdt->ref);
			if (stop_timer)
				f3rp70_bus_wdt_stop(wdt->bus);
		}
	}
	spin_unlock_irqrestore(&wdt->lock, flags);
	if (stop_timer)
		__f3rp70_m3wdt_driver_stop_timer(wdt);
	mutex_unlock(&wdt->op_lock);
	return ret;
}

static int f3rp70_m3wdt_chrdev_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3wdt *wdt = f3rp70_m3wdt_chrdev_from_file(file);
	unsigned long flags;
	bool stop_timer = false;

	mutex_lock(&wdt->op_lock);
	spin_lock_irqsave(&wdt->lock, flags);
	f3rp70_m3wdt_state_release(&wdt->state, &stop_timer);
	if (stop_timer)
		f3rp70_bus_wdt_stop(wdt->bus);
	spin_unlock_irqrestore(&wdt->lock, flags);
	if (stop_timer)
		__f3rp70_m3wdt_driver_stop_timer(wdt);
	mutex_unlock(&wdt->op_lock);
	kref_put(&wdt->ref, __f3rp70_m3wdt_driver_free);
	return 0;
}

static int f3rp70_m3wdt_chrdev_start(struct f3rp70_m3wdt *wdt)
{
	struct pid *old_pid = NULL;
	unsigned long flags;
	bool hw_mode;
	bool reset_mode;
	int ret;

	mutex_lock(&wdt->op_lock);
	spin_lock_irqsave(&wdt->lock, flags);
	if (wdt->removing) {
		ret = -ENODEV;
		goto out_unlock;
	}
	ret = f3rp70_m3wdt_state_start(&wdt->state);
	if (ret)
		goto out_unlock;

	hw_mode = f3rp70_m3wdt_state_is_hw(wdt->state.mode);
	reset_mode = f3rp70_m3wdt_state_is_reset(wdt->state.mode);
	if (hw_mode) {
		ret = f3rp70_bus_wdt_start(wdt->bus, reset_mode);
		if (ret) {
			f3rp70_m3wdt_state_stop(&wdt->state);
			goto out_unlock;
		}
		ret = f3rp70_bus_wdt_kick(wdt->bus);
		if (ret) {
			f3rp70_bus_wdt_stop(wdt->bus);
			f3rp70_m3wdt_state_stop(&wdt->state);
			goto out_unlock;
		}
	}

	old_pid = wdt->pid;
	wdt->pid = hw_mode ? NULL : get_task_pid(current, PIDTYPE_TGID);
	wdt->last_ktime = ktime_get_raw();
	__f3rp70_m3wdt_driver_arm_timer(wdt);

out_unlock:
	spin_unlock_irqrestore(&wdt->lock, flags);
	mutex_unlock(&wdt->op_lock);
	if (old_pid)
		put_pid(old_pid);
	return ret;
}

static int f3rp70_m3wdt_chrdev_stop(struct f3rp70_m3wdt *wdt)
{
	unsigned long flags;
	int ret, hw_ret = 0;

	mutex_lock(&wdt->op_lock);
	spin_lock_irqsave(&wdt->lock, flags);
	ret = wdt->removing ? -ENODEV :
	      f3rp70_m3wdt_state_stop(&wdt->state);
	if (!ret)
		hw_ret = f3rp70_bus_wdt_stop(wdt->bus);
	spin_unlock_irqrestore(&wdt->lock, flags);
	if (!ret)
		__f3rp70_m3wdt_driver_stop_timer(wdt);
	mutex_unlock(&wdt->op_lock);
	return ret ? ret : hw_ret;
}

static long f3rp70_m3wdt_chrdev_ioctl(struct file *file, unsigned int cmd,
				      unsigned long arg)
{
	struct f3rp70_m3wdt *wdt = f3rp70_m3wdt_chrdev_from_file(file);
	unsigned long flags;
	int val;
	int ret;

	switch (cmd) {
	case M3WDT_SETTIMEOUT:
		if (copy_from_user(&val, (int __user *)arg, sizeof(val)))
			return -EFAULT;
		mutex_lock(&wdt->op_lock);
		spin_lock_irqsave(&wdt->lock, flags);
		ret = wdt->removing ? -ENODEV :
		      f3rp70_m3wdt_state_set_timeout(&wdt->state, val);
		spin_unlock_irqrestore(&wdt->lock, flags);
		mutex_unlock(&wdt->op_lock);
		return ret;

	case M3WDT_KEEPALIVE:
		mutex_lock(&wdt->op_lock);
		spin_lock_irqsave(&wdt->lock, flags);
		ret = wdt->removing ? -ENODEV :
		      f3rp70_m3wdt_state_keepalive(&wdt->state);
		if (!ret) {
			wdt->last_ktime = ktime_get_raw();
			if (f3rp70_m3wdt_state_is_hw(wdt->state.mode))
				ret = f3rp70_bus_wdt_kick(wdt->bus);
		}
		spin_unlock_irqrestore(&wdt->lock, flags);
		mutex_unlock(&wdt->op_lock);
		return ret;

	case M3WDT_START:
		return f3rp70_m3wdt_chrdev_start(wdt);

	case M3WDT_STOP:
		return f3rp70_m3wdt_chrdev_stop(wdt);

	case M3WDT_SETMODE:
		if (copy_from_user(&val, (int __user *)arg, sizeof(val)))
			return -EFAULT;
		mutex_lock(&wdt->op_lock);
		spin_lock_irqsave(&wdt->lock, flags);
		ret = wdt->removing ? -ENODEV :
		      f3rp70_m3wdt_state_set_mode(&wdt->state, val);
		spin_unlock_irqrestore(&wdt->lock, flags);
		mutex_unlock(&wdt->op_lock);
		return ret;

	case M3WDT_GETMODE:
		mutex_lock(&wdt->op_lock);
		spin_lock_irqsave(&wdt->lock, flags);
		if (wdt->removing) {
			spin_unlock_irqrestore(&wdt->lock, flags);
			mutex_unlock(&wdt->op_lock);
			return -ENODEV;
		}
		val = wdt->state.mode;
		spin_unlock_irqrestore(&wdt->lock, flags);
		mutex_unlock(&wdt->op_lock);
		if (copy_to_user((int __user *)arg, &val, sizeof(val)))
			return -EFAULT;
		return 0;

	default:
		return -ENOTTY;
	}
}

const struct file_operations __f3rp70_m3wdt_chrdev_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_m3wdt_chrdev_open,
	.release = f3rp70_m3wdt_chrdev_release,
	.unlocked_ioctl = f3rp70_m3wdt_chrdev_ioctl,
	.llseek = noop_llseek,
};
