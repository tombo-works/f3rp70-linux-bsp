// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#include "f3rp70_m3dev_internal.h"

static struct f3rp70_m3dev *f3rp70_m3dev_chrdev_from_file(struct file *file)
{
	return container_of(file->private_data, struct f3rp70_m3dev, misc);
}

static ssize_t f3rp70_m3dev_chrdev_read(struct file *file, char __user *buf,
					size_t count, loff_t *pos)
{
	return -F3RP70_M3DEV_ERR_INVALID_FUNC;
}

static ssize_t f3rp70_m3dev_chrdev_write(struct file *file,
					 const char __user *buf,
					 size_t count, loff_t *pos)
{
	return -F3RP70_M3DEV_ERR_INVALID_FUNC;
}

enum f3rp70_m3dev_chrdev_kind {
	F3RP70_M3DEV_CHRDEV_READ_U16,
	F3RP70_M3DEV_CHRDEV_WRITE_U16,
	F3RP70_M3DEV_CHRDEV_READ_U8,
	F3RP70_M3DEV_CHRDEV_WRITE_U8,
};

struct f3rp70_m3dev_chrdev_op {
	unsigned int cmd;
	enum f3rp70_m3dev_chrdev_kind kind;
	enum f3rp70_m3dev_limit_kind limit;
	union {
		int (*read_u16)(struct f3rp70_m3dev *dev, s32 no, s32 num,
				u16 *out);
		int (*write_u16)(struct f3rp70_m3dev *dev, s32 no, s32 num,
				 const u16 *in);
		int (*read_u8)(struct f3rp70_m3dev *dev, s32 no, s32 num,
			       u8 *out);
		int (*write_u8)(struct f3rp70_m3dev *dev, s32 no, s32 num,
				const u8 *in);
	};
};

static const struct f3rp70_m3dev_chrdev_op f3rp70_m3dev_chrdev_ops[] = {
	{
		.cmd = M3DEV_READ_INTNL_REL,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REL,
		.read_u16 = f3rp70_m3dev_read_internal_relay,
	},
	{
		.cmd = M3DEV_WRITE_INTNL_REL,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REL,
		.write_u16 = f3rp70_m3dev_write_internal_relay,
	},
	{
		.cmd = M3DEV_READ_INTNL_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U8,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REL_B,
		.read_u8 = f3rp70_m3dev_read_internal_relay_b,
	},
	{
		.cmd = M3DEV_WRITE_INTNL_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U8,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REL_B,
		.write_u8 = f3rp70_m3dev_write_internal_relay_b,
	},
	{
		.cmd = M3DEV_READ_INTNL_REG,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REG,
		.read_u16 = f3rp70_m3dev_read_internal_reg,
	},
	{
		.cmd = M3DEV_WRITE_INTNL_REG,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_INTNL_REG,
		.write_u16 = f3rp70_m3dev_write_internal_reg,
	},
	{
		.cmd = M3DEV_READ_COM_REL,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_COM_REL,
		.read_u16 = f3rp70_m3dev_read_com_relay,
	},
	{
		.cmd = M3DEV_WRITE_COM_REL,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_COM_REL,
		.write_u16 = f3rp70_m3dev_write_com_relay,
	},
	{
		.cmd = M3DEV_READ_COM_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U8,
		.limit = F3RP70_M3DEV_LIMIT_COM_REL_B,
		.read_u8 = f3rp70_m3dev_read_com_relay_b,
	},
	{
		.cmd = M3DEV_WRITE_COM_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U8,
		.limit = F3RP70_M3DEV_LIMIT_COM_REL_B,
		.write_u8 = f3rp70_m3dev_write_com_relay_b,
	},
	{
		.cmd = M3DEV_READ_COM_REG,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_COM_REG,
		.read_u16 = f3rp70_m3dev_read_com_reg,
	},
	{
		.cmd = M3DEV_WRITE_COM_REG,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_COM_REG,
		.write_u16 = f3rp70_m3dev_write_com_reg,
	},
	{
		.cmd = M3DEV_READ_LINK_REL,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REL,
		.read_u16 = f3rp70_m3dev_read_link_relay,
	},
	{
		.cmd = M3DEV_WRITE_LINK_REL,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REL,
		.write_u16 = f3rp70_m3dev_write_link_relay,
	},
	{
		.cmd = M3DEV_READ_LINK_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U8,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REL_B,
		.read_u8 = f3rp70_m3dev_read_link_relay_b,
	},
	{
		.cmd = M3DEV_WRITE_LINK_REL_B,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U8,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REL_B,
		.write_u8 = f3rp70_m3dev_write_link_relay_b,
	},
	{
		.cmd = M3DEV_READ_LINK_REG,
		.kind = F3RP70_M3DEV_CHRDEV_READ_U16,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REG,
		.read_u16 = f3rp70_m3dev_read_link_reg,
	},
	{
		.cmd = M3DEV_WRITE_LINK_REG,
		.kind = F3RP70_M3DEV_CHRDEV_WRITE_U16,
		.limit = F3RP70_M3DEV_LIMIT_LINK_REG,
		.write_u16 = f3rp70_m3dev_write_link_reg,
	},
};

static const struct f3rp70_m3dev_chrdev_op *
f3rp70_m3dev_chrdev_find_op(unsigned int cmd)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(f3rp70_m3dev_chrdev_ops); i++) {
		if (f3rp70_m3dev_chrdev_ops[i].cmd == cmd)
			return &f3rp70_m3dev_chrdev_ops[i];
	}
	return NULL;
}

/*
 * Cap temporary bounce-buffer allocations at 64 KiB so unprivileged ioctls
 * against large internal relay/register tables cannot trigger OOM (CWE-770).
 * All default configurations (32 KiB REL_B, 64 KiB REG) and all COM/Link
 * tables fit in a single chunk, preserving full single-lock atomicity.
 */
#define F3RP70_M3DEV_CHRDEV_CHUNK_BYTES	65536U

static long f3rp70_m3dev_chrdev_data_ioctl(struct f3rp70_m3dev *dev,
					   const struct f3rp70_m3dev_chrdev_op *op,
					   unsigned long arg)
{
	struct m3dev_data req;
	size_t elem_size, no_stride;
	size_t max_num = 0;
	size_t total_bytes, alloc_bytes, max_chunk_num;
	size_t remaining, user_off = 0;
	s32 cur_no;
	bool is_write;
	void *kbuf;
	int ret = 0;

	if (copy_from_user(&req, (void __user *)arg, sizeof(req)))
		return -EFAULT;
	if (req.num <= 0)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	ret = __f3rp70_m3dev_driver_max_num(dev, op->limit, &max_num);
	if (ret)
		return ret;
	if ((size_t)req.num > max_num)
		return -F3RP70_M3DEV_ERR_INVALID_NUMBER;

	is_write = op->kind == F3RP70_M3DEV_CHRDEV_WRITE_U16 ||
		   op->kind == F3RP70_M3DEV_CHRDEV_WRITE_U8;
	elem_size = (op->kind == F3RP70_M3DEV_CHRDEV_READ_U8 ||
		     op->kind == F3RP70_M3DEV_CHRDEV_WRITE_U8) ?
		    sizeof(u8) : sizeof(u16);
	no_stride = (op->limit == F3RP70_M3DEV_LIMIT_INTNL_REL) ?
		    F3RP70_M3DEV_WORD_BITS : 1U;
	total_bytes = (size_t)req.num * elem_size;

	/*
	 * Validate full range before looping multi-chunk internal transfers
	 * so an out-of-range tail never causes partial writes on earlier chunks.
	 */
	if (total_bytes > F3RP70_M3DEV_CHRDEV_CHUNK_BYTES) {
		u64 max_span = (u64)max_num * no_stride;
		u64 req_span = (u64)(u32)req.num * no_stride;

		if (req.no <= 0 ||
		    (u64)(u32)(req.no - 1) > max_span - req_span)
			return -F3RP70_M3DEV_ERR_INVALID_NUMBER;
		if (is_write && !access_ok((const void __user *)req.buf,
					   total_bytes))
			return -EFAULT;
	}

	alloc_bytes = total_bytes < F3RP70_M3DEV_CHRDEV_CHUNK_BYTES ?
		      total_bytes : F3RP70_M3DEV_CHRDEV_CHUNK_BYTES;
	max_chunk_num = F3RP70_M3DEV_CHRDEV_CHUNK_BYTES / elem_size;
	kbuf = kvmalloc(alloc_bytes, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	cur_no = req.no;
	remaining = (size_t)req.num;
	while (remaining) {
		size_t step_num = remaining < max_chunk_num ?
				  remaining : max_chunk_num;
		size_t step_bytes = step_num * elem_size;
		u8 __user *ubuf = user_off ?
				  (u8 __user *)req.buf + user_off :
				  (u8 __user *)req.buf;

		if (is_write && copy_from_user(kbuf, ubuf, step_bytes)) {
			ret = -EFAULT;
			break;
		}

		switch (op->kind) {
		case F3RP70_M3DEV_CHRDEV_READ_U16:
			ret = op->read_u16(dev, cur_no, (s32)step_num, kbuf);
			break;
		case F3RP70_M3DEV_CHRDEV_WRITE_U16:
			ret = op->write_u16(dev, cur_no, (s32)step_num, kbuf);
			break;
		case F3RP70_M3DEV_CHRDEV_READ_U8:
			ret = op->read_u8(dev, cur_no, (s32)step_num, kbuf);
			break;
		case F3RP70_M3DEV_CHRDEV_WRITE_U8:
			ret = op->write_u8(dev, cur_no, (s32)step_num, kbuf);
			break;
		}
		if (ret)
			break;

		if (!is_write && copy_to_user(ubuf, kbuf, step_bytes)) {
			ret = -EFAULT;
			break;
		}

		remaining -= step_num;
		user_off += step_bytes;
		if (remaining)
			cur_no += (s32)(step_num * no_stride);
	}

	kvfree(kbuf);
	return ret;
}

static long f3rp70_m3dev_chrdev_ioctl(struct file *file, unsigned int cmd,
				      unsigned long arg)
{
	struct f3rp70_m3dev *dev = f3rp70_m3dev_chrdev_from_file(file);
	const struct f3rp70_m3dev_chrdev_op *op;
	struct m3dev_intnl_set_config set_cfg;
	struct m3dev_intnl_get_config get_cfg;
	struct m3dev_com_config com_cfg;
	struct m3dev_link_config link_cfg;
	int ret;

	switch (cmd) {
	case M3DEV_SET_INTNL_CONFIG:
		if (copy_from_user(&set_cfg, (void __user *)arg, sizeof(set_cfg)))
			return -EFAULT;
		return __f3rp70_m3dev_driver_set_config(dev, set_cfg.location,
							set_cfg.relay_size,
							set_cfg.register_size);

	case M3DEV_GET_INTNL_CONFIG:
		ret = __f3rp70_m3dev_driver_get_config(dev, &get_cfg);
		if (ret)
			return ret;
		if (copy_to_user((void __user *)arg, &get_cfg, sizeof(get_cfg)))
			return -EFAULT;
		return 0;

	case M3DEV_SET_COM_CONFIG:
		if (copy_from_user(&com_cfg, (void __user *)arg,
				   sizeof(com_cfg)))
			return -EFAULT;
		return __f3rp70_m3dev_driver_set_com_config(dev, &com_cfg);

	case M3DEV_GET_COM_CONFIG:
		ret = __f3rp70_m3dev_driver_get_com_config(dev, &com_cfg);
		if (ret)
			return ret;
		if (copy_to_user((void __user *)arg, &com_cfg, sizeof(com_cfg)))
			return -EFAULT;
		return 0;

	case M3DEV_SET_LINK_CONFIG:
		if (copy_from_user(&link_cfg, (void __user *)arg,
				   sizeof(link_cfg)))
			return -EFAULT;
		return __f3rp70_m3dev_driver_set_link_config(dev, &link_cfg);

	case M3DEV_GET_LINK_CONFIG:
		ret = __f3rp70_m3dev_driver_get_link_config(dev, &link_cfg);
		if (ret)
			return ret;
		if (copy_to_user((void __user *)arg, &link_cfg,
				 sizeof(link_cfg)))
			return -EFAULT;
		return 0;

	default:
		op = f3rp70_m3dev_chrdev_find_op(cmd);
		if (op)
			return f3rp70_m3dev_chrdev_data_ioctl(dev, op, arg);
		return -F3RP70_M3DEV_ERR_INVALID_FUNC;
	}
}

const struct file_operations __f3rp70_m3dev_chrdev_fops = {
	.owner = THIS_MODULE,
	.read = f3rp70_m3dev_chrdev_read,
	.write = f3rp70_m3dev_chrdev_write,
	.unlocked_ioctl = f3rp70_m3dev_chrdev_ioctl,
	.llseek = noop_llseek,
};
