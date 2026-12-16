// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/ipc_namespace.h>
#include <linux/mm.h>
#include <linux/nsproxy.h>
#include <linux/proc_ns.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "f3rp70_m3cpu_internal.h"

#define F3RP70_M3CPU_NAME_PREFIX_SHIFT	8U
#define F3RP70_M3CPU_NAME_PREFIX_MASK	0xffU

enum f3rp70_m3cpu_type {
	F3RP70_M3CPU_TYPE_NONE = 0,
	F3RP70_M3CPU_TYPE_SF = 1,
	F3RP70_M3CPU_TYPE_MB = 2,
	F3RP70_M3CPU_TYPE_C = 3,
	F3RP70_M3CPU_TYPE_R = 4,
};

static int f3rp70_m3cpu_chrdev_cpu_type(const struct f3rp70_bus_module_info *mod)
{
	if ((mod->type & F3RP70_M3CPU_MOD_TYPE_MASK) !=
	    F3RP70_M3CPU_MOD_TYPE_CPU)
		return F3RP70_M3CPU_TYPE_NONE;
	/*
	 * F3IOMOD_T.mdnm stores each 16-bit bus word byte-swapped
	 * ([char1, char0, char3, char2]), so bits [15:8] hold the first
	 * ASCII series prefix character (e.g., 'R' in "RP70").
	 */
	switch ((mod->name >> F3RP70_M3CPU_NAME_PREFIX_SHIFT) &
		F3RP70_M3CPU_NAME_PREFIX_MASK) {
	case 'S':
	case 'F':
		return F3RP70_M3CPU_TYPE_SF;
	case 'M':
	case 'B':
		return F3RP70_M3CPU_TYPE_MB;
	case 'C':
		return F3RP70_M3CPU_TYPE_C;
	case 'R':
		return F3RP70_M3CPU_TYPE_R;
	default:
		return F3RP70_M3CPU_TYPE_NONE;
	}
}

static long f3rp70_m3cpu_chrdev_read_info(struct f3rp70_m3cpu *cpu,
					  unsigned int cmd, unsigned long arg)
{
	struct f3rp70_bus_module_info mods[F3RP70_M3CPU_SLOTS];
	struct f3rp70_bus_system sys;
	int types[F3RP70_M3CPU_SLOTS];
	unsigned int i;
	int ret;

	if (cmd == M3CPU_NOTIFY_GET_NUM) {
		mutex_lock(&cpu->lock);
		ret = cpu->removing ? -ENODEV :
		      f3rp70_bus_get_system(cpu->bus, &sys);
		mutex_unlock(&cpu->lock);
		if (ret)
			return ret;
		return copy_to_user((void __user *)arg, &sys.cpuno,
				    sizeof(sys.cpuno)) ? -EFAULT : 0;
	}

	mutex_lock(&cpu->lock);
	ret = cpu->removing ? -ENODEV :
	      f3rp70_bus_read_modules(cpu->bus, 0, 1, F3RP70_M3CPU_SLOTS, mods);
	mutex_unlock(&cpu->lock);
	if (ret)
		return ret;
	for (i = 0; i < F3RP70_M3CPU_SLOTS; i++)
		types[i] = f3rp70_m3cpu_chrdev_cpu_type(&mods[i]);
	return copy_to_user((void __user *)arg, types, sizeof(types)) ?
	       -EFAULT : 0;
}

static long f3rp70_m3cpu_chrdev_access_com(struct f3rp70_m3cpu *cpu,
					   bool is_write, unsigned long arg)
{
	struct m3cpu_access_com req;
	struct f3rp70_bus_module_info mod;
	u16 *buf;
	size_t bytes;
	int ret;

	if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
		return -EFAULT;
	if (req.cpuno < 1 || req.cpuno > F3RP70_M3CPU_SLOTS)
		return -F3RP70_M3CPU_ERR_INVALID_SLOT;

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else
		ret = f3rp70_bus_read_modules(cpu->bus, 0, req.cpuno, 1, &mod);
	mutex_unlock(&cpu->lock);
	if (ret)
		return ret;
	if (!mod.name)
		return -F3RP70_M3CPU_ERR_MODULE_NOT_FOUND;
	if ((mod.type & F3RP70_M3CPU_MOD_TYPE_MASK) !=
	    F3RP70_M3CPU_MOD_TYPE_CPU)
		return -F3RP70_M3CPU_ERR_INVALID_MODULE;
	if (!req.count && !req.pdata)
		return -F3RP70_M3CPU_ERR_INVALID_NUMBER;
	if ((u32)req.start + (u32)req.count > F3RP70_BUS_CPU_CRA_WORDS)
		return -F3RP70_M3CPU_ERR_INVALID_NUMBER;
	if (!req.count)
		return 0;

	bytes = (size_t)req.count * sizeof(*buf);
	buf = kvcalloc(req.count, sizeof(*buf), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	if (is_write && copy_from_user(buf, (void __user *)req.pdata, bytes)) {
		kvfree(buf);
		return -EFAULT;
	}

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else if (is_write)
		ret = f3rp70_bus_cpu_cra_write16(cpu->bus, req.cpuno,
						 req.start, buf, req.count);
	else
		ret = f3rp70_bus_cpu_cra_read16(cpu->bus, req.cpuno,
						req.start, buf, req.count);
	mutex_unlock(&cpu->lock);

	if (ret) {
		kvfree(buf);
		return ret == -ENODEV ? -ENODEV : -F3RP70_M3CPU_ERR_INTERNAL;
	}

	if (!is_write && copy_to_user((void __user *)req.pdata, buf, bytes)) {
		kvfree(buf);
		return -EFAULT;
	}

	kvfree(buf);
	return 0;
}

static long f3rp70_m3cpu_chrdev_access_cmd(struct f3rp70_m3cpu *cpu,
					   bool little_endian,
					   unsigned long arg)
{
	struct m3cpu_cmd *cmd;
	long ret;

	cmd = kvzalloc(sizeof(*cmd), GFP_KERNEL);
	if (!cmd)
		return -ENOMEM;
	if (copy_from_user(cmd, (void __user *)arg, sizeof(*cmd))) {
		kvfree(cmd);
		return -EFAULT;
	}

	ret = __f3rp70_m3cpu_client_access_cmd(cpu, cmd, little_endian);

	/*
	 * Legacy 4.14 copies struct m3cpu_cmd back even when returning -EIO so
	 * callers can inspect mcmdResponse.errorCode.
	 */
	if (copy_to_user((void __user *)arg, cmd, sizeof(*cmd)))
		ret = -EFAULT;
	kvfree(cmd);
	return ret;
}

static long f3rp70_m3cpu_chrdev_notify_send(struct f3rp70_m3cpu *cpu,
					    unsigned long arg)
{
	struct m3cpu_notify_signal signal;
	long ret;

	if (copy_from_user(&signal, (void __user *)arg, sizeof(signal)))
		return -EFAULT;

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else if (cpu->irq < 0)
		ret = -F3RP70_M3CPU_ERR_INVALID_FUNC;
	else
		ret = __f3rp70_m3cpu_event_send(cpu, &signal);
	mutex_unlock(&cpu->lock);
	return ret;
}

static long f3rp70_m3cpu_chrdev_notify_reg(struct f3rp70_m3cpu *cpu,
					   bool enable, unsigned long arg)
{
	struct m3cpu_notify_irq req;
	long ret;

	if (!current->nsproxy || !current->nsproxy->ipc_ns ||
	    current->nsproxy->ipc_ns->ns.inum != PROC_IPC_INIT_INO)
		return -EXDEV;
	if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
		return -EFAULT;

	mutex_lock(&cpu->lock);
	if (cpu->removing)
		ret = -ENODEV;
	else if (cpu->irq < 0)
		ret = -F3RP70_M3CPU_ERR_INVALID_FUNC;
	else
		ret = __f3rp70_m3cpu_event_register(cpu, req.slot, enable,
						    req.qid);
	mutex_unlock(&cpu->lock);
	return ret;
}

static int f3rp70_m3cpu_chrdev_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct f3rp70_m3cpu *cpu = container_of(misc, struct f3rp70_m3cpu, misc);
	int ret = 0;

	mutex_lock(&cpu->lock);
	if (cpu->removing) {
		ret = -ENODEV;
	} else {
		kref_get(&cpu->ref);
		file->private_data = cpu;
	}
	mutex_unlock(&cpu->lock);
	return ret;
}

static int f3rp70_m3cpu_chrdev_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3cpu *cpu = file->private_data;

	kref_put(&cpu->ref, __f3rp70_m3cpu_driver_free);
	return 0;
}

static long f3rp70_m3cpu_chrdev_ioctl(struct file *file, unsigned int cmd,
				      unsigned long arg)
{
	struct f3rp70_m3cpu *cpu = file->private_data;
	long ret;

	if (cmd == M3CPU_ACCS_CMD || cmd == M3CPU_ACCS_CMD_BIG)
		ret = f3rp70_m3cpu_chrdev_access_cmd(cpu,
						     cmd == M3CPU_ACCS_CMD,
						     arg);
	else if (cmd == M3CPU_READ_COM || cmd == M3CPU_WRITE_COM)
		ret = f3rp70_m3cpu_chrdev_access_com(cpu,
						     cmd == M3CPU_WRITE_COM,
						     arg);
	else if (cmd == M3CPU_NOTIFY_GET_NUM || cmd == M3CPU_NOTIFY_GET_TYPE)
		ret = f3rp70_m3cpu_chrdev_read_info(cpu, cmd, arg);
	else if (cmd == M3CPU_NOTIFY_SEND)
		ret = f3rp70_m3cpu_chrdev_notify_send(cpu, arg);
	else if (cmd == M3CPU_NOTIFY_ENABLE || cmd == M3CPU_NOTIFY_DISABLE)
		ret = f3rp70_m3cpu_chrdev_notify_reg(cpu,
						     cmd == M3CPU_NOTIFY_ENABLE,
						     arg);
	else
		ret = _IOC_TYPE(cmd) == F3RP70_M3CPU_MAGIC ?
		      -F3RP70_M3CPU_ERR_INVALID_FUNC : -ENOTTY;

	if (ret)
		dev_warn_ratelimited(cpu->dev, "CPU ioctl %#x failed: %ld\n",
				     cmd, ret);
	return ret;
}

const struct file_operations __f3rp70_m3cpu_chrdev_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_m3cpu_chrdev_open,
	.release = f3rp70_m3cpu_chrdev_release,
	.unlocked_ioctl = f3rp70_m3cpu_chrdev_ioctl,
};
