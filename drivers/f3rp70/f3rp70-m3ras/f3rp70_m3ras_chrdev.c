// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/ipc_namespace.h>
#include <linux/nsproxy.h>
#include <linux/proc_ns.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "f3rp70_m3ras_internal.h"

/* Legacy 4.14 m3ras_check_cpu() inspects bits [4:3] of peer CPU status byte. */
#define F3RP70_M3RAS_CPU_FAIL_MASK	0x18U

static bool f3rp70_m3ras_chrdev_in_init_ipc_ns(void)
{
	return current->nsproxy && current->nsproxy->ipc_ns &&
	       current->nsproxy->ipc_ns->ns.inum == PROC_IPC_INIT_INO;
}

static long f3rp70_m3ras_chrdev_check_lr(struct f3rp70_m3ras *ras,
					 unsigned long arg)
{
	struct f3rp70_bus_module_info *mods;
	struct m3ras_lr_status lr;
	unsigned int i;
	long ret;

	if (!arg)
		return -EFAULT;

	mods = kcalloc(F3RP70_BUS_SLOTS, sizeof(*mods), GFP_KERNEL);
	if (!mods)
		return -ENOMEM;

	memset(&lr, 0, sizeof(lr));
	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
		goto out_unlock;
	}
	ret = f3rp70_bus_read_modules(ras->bus, 0, 1, F3RP70_BUS_SLOTS, mods);
	if (ret)
		goto out_unlock;

	for (i = 0; i < F3RP70_BUS_SLOTS; i++) {
		u32 status_word = 0;
		int io_ret;

		if (mods[i].type != F3RP70_BUS_MOD_TYPE_EXTR)
			continue;
		io_ret = f3rp70_bus_ras_read_lr_status(ras->bus, i + 1U,
						       &status_word);
		if (io_ret) {
			ret = io_ret == -ENODEV ? -ENODEV :
						  -F3RP70_M3RAS_ERR_BUS;
			goto out_unlock;
		}
		io_ret = f3rp70_m3ras_lr_eval_slot(&ras->lr_state, i + 1U,
						   status_word, &lr);
		if (io_ret) {
			ret = io_ret;
			goto out_unlock;
		}
	}
	ret = (lr.wire_disconnect || lr.wire_change) ?
	      -F3RP70_M3RAS_ERR_LRCHK : 0;

out_unlock:
	mutex_unlock(&ras->lock);
	kfree(mods);
	/*
	 * 4.14 f3rp7x_ras.c contract: copy m3ras_lr_status back to user space
	 * even when returning -F3RP70_M3RAS_ERR_LRCHK or -F3RP70_M3RAS_ERR_BUS
	 * so callers can inspect wire_change/wire_disconnect/wire_ng_position.
	 */
	if (ret && ret != -F3RP70_M3RAS_ERR_LRCHK &&
	    ret != -F3RP70_M3RAS_ERR_BUS)
		return ret;
	if (copy_to_user((void __user *)arg, &lr, sizeof(lr)))
		return -EFAULT;
	return ret;
}

static long f3rp70_m3ras_chrdev_check_cpu(struct f3rp70_m3ras *ras,
					  unsigned long arg)
{
	struct f3rp70_bus_system sys;
	struct m3ras_cpu_status cpu;
	unsigned int slot;
	long ret;

	if (copy_from_user(&cpu, (void __user *)arg, sizeof(cpu)))
		return -EFAULT;

	cpu.cpu_status = 0;
	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
		goto out_unlock;
	}
	ret = f3rp70_bus_get_system(ras->bus, &sys);
	if (ret)
		goto out_unlock;

	for (slot = 1; slot <= F3RP70_BUS_CPU_SLOTS; slot++) {
		u8 status = 0;
		int io_ret;

		/*
		 * Match 4.14 m3ras_check_cpu(): skip self via sys.cpuno and
		 * report peer failures as a 0-based slot bitmask (1 << (slot - 1)).
		 */
		if (slot == sys.cpuno || !sys.cpuad[slot - 1])
			continue;
		io_ret = f3rp70_bus_ras_read_cpu_status(ras->bus, slot,
							&status);
		if (io_ret) {
			ret = io_ret == -ENODEV ? -ENODEV :
						  -F3RP70_M3RAS_ERR_BUS;
			goto out_unlock;
		}
		if (status & F3RP70_M3RAS_CPU_FAIL_MASK) {
			cpu.cpu_status |= 1 << (slot - 1);
			if (cpu.do_output) {
				int fail_ret;

				fail_ret = f3rp70_bus_ras_send_cpu_fail(ras->bus,
									slot);
				if (fail_ret == -ENODEV) {
					ret = -ENODEV;
					goto out_unlock;
				}
				if (fail_ret)
					dev_warn_ratelimited(ras->dev,
							     "CPU fail notify slot=%u failed: %d\n",
							     slot, fail_ret);
			}
		}
	}
	ret = cpu.cpu_status ? -F3RP70_M3RAS_ERR_CPUCHK : 0;

out_unlock:
	mutex_unlock(&ras->lock);
	/*
	 * 4.14 f3rp7x_ras.c contract: copy cpu_status back to user space even
	 * when returning -F3RP70_M3RAS_ERR_CPUCHK or -F3RP70_M3RAS_ERR_BUS so
	 * callers can inspect the failed peer CPU bitmask.
	 */
	if (ret && ret != -F3RP70_M3RAS_ERR_CPUCHK &&
	    ret != -F3RP70_M3RAS_ERR_BUS)
		return ret;
	if (copy_to_user((void __user *)arg, &cpu, sizeof(cpu)))
		return -EFAULT;
	return ret;
}

static long f3rp70_m3ras_chrdev_reset(struct f3rp70_m3ras *ras)
{
	long ret;

	mutex_lock(&ras->lock);
	ret = ras->alarm.stopping ? -ENODEV : f3rp70_bus_ras_reset(ras->bus);
	mutex_unlock(&ras->lock);
	return ret;
}

static long f3rp70_m3ras_chrdev_fail_output(struct f3rp70_m3ras *ras,
					    unsigned long arg)
{
	struct f3rp70_bus_system sys;
	long ret;

	/*
	 * 4.14 libm3 binaries call ioctl(fd, M3RAS_FAIL_OUTPUT, cpuno) passing
	 * the 1-based CPU number directly as an integer (1..4) despite the
	 * _IOW('P', 12, int) encoding.
	 */
	if (arg < 1 || arg > F3RP70_BUS_CPU_SLOTS)
		return -EINVAL;

	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
		goto out_unlock;
	}
	ret = f3rp70_bus_get_system(ras->bus, &sys);
	if (ret)
		goto out_unlock;
	if (sys.cpumlt > 1) {
		int fail_ret;

		fail_ret = f3rp70_bus_ras_send_cpu_fail(ras->bus,
							(unsigned int)arg);
		if (fail_ret == -ENODEV) {
			ret = -ENODEV;
			goto out_unlock;
		}
		if (fail_ret)
			dev_warn_ratelimited(ras->dev,
					     "CPU fail notify slot=%lu failed: %d\n",
					     arg, fail_ret);
	}
	ret = f3rp70_bus_ras_assert_system_fail(ras->bus);

out_unlock:
	mutex_unlock(&ras->lock);
	return ret;
}

static long f3rp70_m3ras_chrdev_notify_fail(struct f3rp70_m3ras *ras,
					    unsigned long arg)
{
	struct m3ras_notify_fail req;
	long ret;

	if (!f3rp70_m3ras_chrdev_in_init_ipc_ns())
		return -EXDEV;
	if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
		return -EFAULT;

	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
	} else if (ras->fail_irq < 0) {
		ret = -EOPNOTSUPP;
	} else {
		ret = f3rp70_m3ras_alarm_register_fail(&ras->alarm, req.mode,
						       req.qid);
		if (!ret && !ras->fail_irq_enabled) {
			enable_irq(ras->fail_irq);
			ras->fail_irq_enabled = true;
		}
	}
	mutex_unlock(&ras->lock);
	return ret;
}

static long f3rp70_m3ras_chrdev_notify_heat(struct f3rp70_m3ras *ras,
					    unsigned long arg)
{
	long ret;

	if (!f3rp70_m3ras_chrdev_in_init_ipc_ns())
		return -EXDEV;

	/*
	 * 4.14 libm3 binaries call ioctl(fd, M3RAS_NOTIFY_HEAT, msgqid)
	 * passing the queue ID directly as an integer rather than a user
	 * pointer. Switching to copy_from_user() would fail with -EFAULT,
	 * and changing _IOW('P', 22, int) to _IO('P', 22) would alter the
	 * ioctl command number and break existing binaries with -ENOTTY.
	 */
	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
	} else if (ras->alarm_irq < 0 || !ras->pl_alarm_ready) {
		ret = -EOPNOTSUPP;
	} else {
		ret = f3rp70_m3ras_alarm_register_heat(&ras->alarm, (int)arg);
		if (!ret && !ras->alarm_irq_enabled) {
			enable_irq(ras->alarm_irq);
			ras->alarm_irq_enabled = true;
		}
	}
	mutex_unlock(&ras->lock);
	return ret;
}

static int f3rp70_m3ras_chrdev_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct f3rp70_m3ras *ras = container_of(misc, struct f3rp70_m3ras, misc);
	int ret = 0;

	mutex_lock(&ras->lock);
	if (ras->alarm.stopping) {
		ret = -ENODEV;
	} else {
		kref_get(&ras->ref);
		file->private_data = ras;
	}
	mutex_unlock(&ras->lock);
	return ret;
}

static int f3rp70_m3ras_chrdev_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3ras *ras = file->private_data;

	kref_put(&ras->ref, __f3rp70_m3ras_driver_free);
	return 0;
}

static long f3rp70_m3ras_chrdev_ioctl(struct file *file, unsigned int cmd,
				      unsigned long arg)
{
	struct f3rp70_m3ras *ras = file->private_data;
	long ret;

	switch (cmd) {
	case M3RAS_LR_CHK:
		ret = f3rp70_m3ras_chrdev_check_lr(ras, arg);
		break;
	case M3RAS_CPU_CHK:
		ret = f3rp70_m3ras_chrdev_check_cpu(ras, arg);
		break;
	case M3RAS_RESET:
		ret = f3rp70_m3ras_chrdev_reset(ras);
		break;
	case M3RAS_FAIL_OUTPUT:
		ret = f3rp70_m3ras_chrdev_fail_output(ras, arg);
		break;
	case M3RAS_NOTIFY_FAIL:
		ret = f3rp70_m3ras_chrdev_notify_fail(ras, arg);
		break;
	case M3RAS_NOTIFY_HEAT:
		ret = f3rp70_m3ras_chrdev_notify_heat(ras, arg);
		break;
	default:
		ret = -ENOTTY;
		break;
	}
	if (ret && ret != -F3RP70_M3RAS_ERR_LRCHK &&
	    ret != -F3RP70_M3RAS_ERR_CPUCHK)
		dev_warn_ratelimited(ras->dev, "RAS ioctl %#x failed: %ld\n",
				     cmd, ret);
	return ret;
}

const struct file_operations __f3rp70_m3ras_chrdev_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_m3ras_chrdev_open,
	.release = f3rp70_m3ras_chrdev_release,
	.unlocked_ioctl = f3rp70_m3ras_chrdev_ioctl,
};
