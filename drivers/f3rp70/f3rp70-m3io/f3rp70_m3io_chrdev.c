// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/ipc_namespace.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/nsproxy.h>
#include <linux/proc_ns.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "f3rp70_m3io_internal.h"

#define F3RP70_M3IO_SRAM_CHUNK_SIZE	65536U

static long f3rp70_m3io_chrdev_sram_xfer(struct f3rp70_m3io *io,
					 unsigned long arg, bool is_restore)
{
	const size_t total = is_restore ? F3RP70_SRAM_RESTORE_SIZE :
					  F3RP70_SRAM_TOTAL_SIZE;
	struct f3rp70_sram *sram;
	size_t offset = 0;
	u8 *chunk;
	bool removing;
	int ret;

	mutex_lock(&io->lock);
	removing = io->removing;
	mutex_unlock(&io->lock);
	if (removing)
		return -ENODEV;

	if (!arg)
		return -F3RP70_M3IO_ERR_BAD_PARAM;
	if (!access_ok((void __user *)arg, total))
		return -EFAULT;

	ret = f3rp70_sram_get_active(&sram);
	if (ret)
		return -F3RP70_M3IO_ERR_BAD_IOCTL;

	chunk = kvmalloc(F3RP70_M3IO_SRAM_CHUNK_SIZE, GFP_KERNEL);
	if (!chunk) {
		f3rp70_sram_put(sram);
		return -ENOMEM;
	}

	/*
	 * Run 8 MiB STORE / 7.75 MiB RESTORE outside io->lock so RT I/O
	 * interrupts are never blocked by bulk user-space SRAM transfers.
	 */
	while (offset < total) {
		size_t step = total - offset;

		if (step > F3RP70_M3IO_SRAM_CHUNK_SIZE)
			step = F3RP70_M3IO_SRAM_CHUNK_SIZE;
		if (is_restore) {
			if (copy_from_user(chunk,
					   (const u8 __user *)arg + offset,
					   step)) {
				ret = -EFAULT;
				break;
			}
			ret = f3rp70_sram_write_restore(sram, offset, chunk,
							step);
		} else {
			ret = f3rp70_sram_read_all(sram, offset, chunk, step);
			if (!ret && copy_to_user((u8 __user *)arg + offset,
						 chunk, step))
				ret = -EFAULT;
		}
		if (ret)
			break;
		offset += step;
	}

	kvfree(chunk);
	f3rp70_sram_put(sram);
	return ret;
}

/*
 * F3IOMOD_T.mdnm stores four ASCII characters across two big-endian 16-bit
 * halves read on little-endian ARM32, so adjacent byte pairs are swapped
 * ([15:8], [7:0], [31:24], [23:16]).
 */
static void f3rp70_m3io_chrdev_module_name(u32 raw, char name[4])
{
	name[0] = (char)(raw >> 8);
	name[1] = (char)raw;
	name[2] = (char)(raw >> 24);
	name[3] = (char)(raw >> 16);
}

static long f3rp70_m3io_chrdev_read_info(struct f3rp70_m3io *io,
					 unsigned int cmd, unsigned long arg)
{
	struct f3rp70_bus_module_info single_mod;
	struct f3rp70_bus_module_info *mods = &single_mod;
	union {
		struct m3io_module_address address;
		struct m3io_module_id id;
		struct m3io_module_information info;
	} payload;
	unsigned int size, unit, slot, count, i;
	int ret;

	size = cmd == M3IO_GET_MODULE_ADDRESS ? sizeof(payload.address) :
	       cmd == M3IO_GET_MODULE_ID ? sizeof(payload.id) :
					   sizeof(payload.info);
	if (copy_from_user(&payload, (void __user *)arg, size))
		return -EFAULT;

	unit = cmd == M3IO_GET_MODULE_ADDRESS ? payload.address.unit :
	       cmd == M3IO_GET_MODULE_ID ? payload.id.unit :
					   payload.info.unit;
	if (unit >= F3RP70_BUS_UNITS)
		return -F3RP70_M3IO_ERR_BAD_UNIT;
	slot = cmd == M3IO_GET_MODULE_INFORMATION ? payload.info.slot : 1;
	if (!slot || slot > F3RP70_BUS_SLOTS)
		return -F3RP70_M3IO_ERR_BAD_SLOT;
	count = cmd == M3IO_GET_MODULE_INFORMATION ? 1 : F3RP70_BUS_SLOTS;

	if (count > 1) {
		mods = kcalloc(count, sizeof(*mods), GFP_KERNEL);
		if (!mods)
			return -ENOMEM;
	}

	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      f3rp70_bus_read_modules(io->bus, unit, slot, count, mods);
	mutex_unlock(&io->lock);
	if (ret)
		goto out_free;

	for (i = 0; i < count; i++) {
		const struct f3rp70_bus_module_info *raw = &mods[i];

		if (cmd == M3IO_GET_MODULE_ID) {
			f3rp70_m3io_chrdev_module_name(raw->name,
						       payload.id.names[i]);
		} else if (cmd == M3IO_GET_MODULE_ADDRESS) {
			u32 start = raw->address >= F3RP70_M3IO_LEGACY_ADDR_BASE ?
				    raw->address - F3RP70_M3IO_LEGACY_ADDR_BASE : 0;

			payload.address.members[i] = (struct m3io_module_address_member) {
				.start = start,
				.data_offset = raw->register_offset,
				.data_bytes = raw->register_bytes,
				.input_offset = raw->input_offset,
				.input_bytes = raw->input_bytes,
				.output_offset = raw->output_offset,
				.output_bytes = raw->output_bytes,
				.input_register_offset = raw->register_offset,
				.input_register_bytes = raw->register_bytes,
				.output_register_offset = raw->register_offset,
				.output_register_bytes = raw->register_bytes,
				.mode_offset = raw->mode_offset,
				.mode_bytes = raw->mode_bytes,
				.mask_offset = raw->mask_offset,
				.mask_bytes = raw->mask_bytes,
				.status_offset = raw->status_offset,
				.status_bytes = raw->status_bytes,
			};
		} else {
			if (!raw->name) {
				ret = -F3RP70_M3IO_ERR_NO_MODULE;
				goto out_free;
			}
			payload.info.enabled = !!raw->cardid;
			f3rp70_m3io_chrdev_module_name(raw->cardid ? raw->name : 0,
						       payload.info.name);
			payload.info.bytes = raw->cardid ?
					     (u16)(raw->end - raw->address + 1) : 0;
			payload.info.input_bits = raw->cardid ?
						  (u16)(raw->input_bytes /
							F3RP70_BUS_WORD_BYTES *
							F3RP70_M3IO_WORD_BITS) : 0;
			payload.info.output_bits = raw->cardid ?
						   (u16)(raw->output_bytes /
							 F3RP70_M3IO_OUTPUT_STRIDE *
							 F3RP70_M3IO_WORD_BITS) : 0;
			payload.info.register_words = raw->cardid ?
						      (u16)(raw->register_bytes /
							    F3RP70_BUS_WORD_BYTES) : 0;
		}
	}
	ret = copy_to_user((void __user *)arg, &payload, size) ? -EFAULT : 0;

out_free:
	if (mods != &single_mod)
		kfree(mods);
	return ret;
}

/*
 * Convert 4.14 /dev/m3io 1-based relay contact numbering to 1-based word (or
 * bit) indices, matching legacy calcDataOffset(ACC_OUT_RELAY) including mixed
 * I/O module input-contact subtraction (top -= input_bytes * 8).
 */
static int f3rp70_m3io_chrdev_resolve_output_pos(struct f3rp70_m3io *io,
						 unsigned int unit,
						 unsigned int slot,
						 unsigned int position,
						 bool is_point,
						 unsigned int *resolved)
{
	struct f3rp70_bus_module_info mod;
	struct f3rp70_m3io_module_caps caps;
	unsigned int input_bits;
	int ret;

	ret = __f3rp70_m3io_access_read_mod(io, unit, slot, &mod);
	if (ret)
		return ret;
	ret = f3rp70_m3io_module_validate_output(&mod, &caps);
	if (ret)
		return __f3rp70_m3io_access_map_validate_err(ret);
	if (!position)
		return -F3RP70_M3IO_ERR_BAD_PARAM;

	input_bits = (unsigned int)mod.input_bytes * 8U;
	if (input_bits) {
		if (position <= input_bits)
			return -F3RP70_M3IO_ERR_BAD_PARAM;
		position -= input_bits;
	}
	*resolved = is_point ? position :
		    (position - 1U) / F3RP70_M3IO_WORD_BITS + 1U;
	return 0;
}

static long f3rp70_m3io_chrdev_output_ioctl(struct f3rp70_m3io *io,
					    unsigned int cmd, unsigned long arg)
{
	struct m3io_output output;
	struct m3io_input_point point;
	u16 data[ARRAY_SIZE(output.blocks)];
	u16 mask[ARRAY_SIZE(output.blocks)];
	unsigned int i, resolved = 0;
	int ret;

	if (cmd == M3IO_WRITE_OUTPUT_POINT) {
		if (copy_from_user(&point, (void __user *)arg, sizeof(point)))
			return -EFAULT;
		mutex_lock(&io->lock);
		if (io->removing) {
			ret = -ENODEV;
		} else {
			ret = f3rp70_m3io_chrdev_resolve_output_pos(io,
								    point.unit,
								    point.slot,
								    point.position,
								    true,
								    &resolved);
			if (!ret)
				ret = __f3rp70_m3io_access_write_output_point(io,
									      point.unit,
									      point.slot,
									      resolved,
									      point.data);
		}
		mutex_unlock(&io->lock);
		return ret;
	}

	if (copy_from_user(&output, (void __user *)arg, sizeof(output)))
		return -EFAULT;

	/*
	 * Validate unit/slot/module before checking words count so 4.14 error
	 * precedence (unit/slot/no-module/invalid-module > BAD_PARAM) holds.
	 */
	if (cmd == M3IO_WRITE_OUTPUT) {
		mutex_lock(&io->lock);
		if (io->removing) {
			ret = -ENODEV;
		} else {
			ret = f3rp70_m3io_chrdev_resolve_output_pos(io,
								    output.unit,
								    output.slot,
								    output.position,
								    false,
								    &resolved);
			if (!ret && (!output.words ||
				     output.words > ARRAY_SIZE(output.blocks)))
				ret = -F3RP70_M3IO_ERR_BAD_PARAM;
			if (!ret) {
				for (i = 0; i < output.words; i++) {
					data[i] = output.blocks[i].data;
					mask[i] = output.blocks[i].mask;
				}
				ret = __f3rp70_m3io_access_write_output(io,
									output.unit,
									output.slot,
									resolved,
									output.words,
									data,
									mask);
			}
		}
		mutex_unlock(&io->lock);
		return ret;
	}

	mutex_lock(&io->lock);
	if (io->removing) {
		ret = -ENODEV;
	} else {
		ret = f3rp70_m3io_chrdev_resolve_output_pos(io, output.unit,
							    output.slot,
							    output.position,
							    false, &resolved);
		if (!ret && (!output.words ||
			     output.words > ARRAY_SIZE(output.blocks)))
			ret = -F3RP70_M3IO_ERR_BAD_PARAM;
		if (!ret)
			ret = __f3rp70_m3io_access_read_output(io, output.unit,
							       output.slot,
							       resolved,
							       output.words,
							       data);
	}
	mutex_unlock(&io->lock);
	if (ret)
		return ret;
	for (i = 0; i < output.words; i++)
		output.blocks[i].data = data[i];
	return copy_to_user((void __user *)arg, &output, sizeof(output)) ?
	       -EFAULT : 0;
}

static long f3rp70_m3io_chrdev_input_ioctl(struct f3rp70_m3io *io,
					   unsigned int cmd, unsigned long arg)
{
	struct m3io_notify_mode mode;
	struct m3io_input_point point;
	unsigned int first_word;
	int ret;

	if (cmd == M3IO_READ_INPUT_POINT) {
		if (copy_from_user(&point, (void __user *)arg, sizeof(point)))
			return -EFAULT;
		mutex_lock(&io->lock);
		ret = io->removing ? -ENODEV :
		      __f3rp70_m3io_access_read_input(io, point.unit,
						      point.slot,
						      point.position, 1, 1,
						      true, &point.data);
		mutex_unlock(&io->lock);
		if (ret)
			return ret;
		return copy_to_user((void __user *)arg, &point, sizeof(point)) ?
		       -EFAULT : 0;
	}

	if (copy_from_user(&mode, (void __user *)arg, sizeof(mode)))
		return -EFAULT;

	/* 4.14 M3IO_READ_INPUT passes 1-based relay contact numbers (1, 17, ...). */
	first_word = mode.first ?
		     (mode.first - 1U) / F3RP70_M3IO_WORD_BITS + 1U : 0U;
	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_read_input(io, mode.unit, mode.slot,
					      first_word, mode.words,
					      ARRAY_SIZE(mode.data), false,
					      mode.data);
	mutex_unlock(&io->lock);
	if (ret)
		return ret;
	return copy_to_user((void __user *)arg, &mode, sizeof(mode)) ?
	       -EFAULT : 0;
}

static long f3rp70_m3io_chrdev_mode_ioctl(struct f3rp70_m3io *io,
					  unsigned int cmd, unsigned long arg)
{
	struct m3io_notify_mode mode;
	int ret;

	if (copy_from_user(&mode, (void __user *)arg, sizeof(mode)))
		return -EFAULT;

	/*
	 * Validate unit/slot/module and caps.mode_words inside access_*_mode()
	 * while capping transfer count to ARRAY_SIZE(mode.data) (8 words) so
	 * MODE offsets >= 9W (e.g. F3DA04-6R 100W, F3HA12-1R 200W) work and
	 * 4.14 error precedence (unit/slot/no_module before BAD_PARAM) holds.
	 */
	mutex_lock(&io->lock);
	if (io->removing)
		ret = -ENODEV;
	else if (cmd == M3IO_NOTIFY_WRITE_MODE)
		ret = __f3rp70_m3io_access_write_mode(io, mode.unit, mode.slot,
						      mode.first, mode.words,
						      ARRAY_SIZE(mode.data),
						      mode.data);
	else
		ret = __f3rp70_m3io_access_read_mode(io, mode.unit, mode.slot,
						     mode.first, mode.words,
						     ARRAY_SIZE(mode.data),
						     mode.data);
	mutex_unlock(&io->lock);
	if (ret || cmd == M3IO_NOTIFY_WRITE_MODE)
		return ret;
	return copy_to_user((void __user *)arg, &mode, sizeof(mode)) ?
	       -EFAULT : 0;
}

static long f3rp70_m3io_chrdev_notify_ioctl(struct f3rp70_m3io *io,
					    unsigned int cmd, unsigned long arg)
{
	struct m3io_notify_irq irq_req;
	enum f3rp70_m3io_reg_action action;
	int ret;

	switch (cmd) {
	case M3IO_NOTIFY_ENABLE:
		action = F3RP70_M3IO_REG_ENABLE;
		break;
	case M3IO_NOTIFY_DISABLE:
		action = F3RP70_M3IO_REG_DISABLE;
		break;
	case M3IO_NOTIFY_MASK:
		action = F3RP70_M3IO_REG_MASK;
		break;
	default:
		return -ENOTTY;
	}

	if (!current->nsproxy || !current->nsproxy->ipc_ns ||
	    current->nsproxy->ipc_ns->ns.inum != PROC_IPC_INIT_INO)
		return -EXDEV;
	if (copy_from_user(&irq_req, (void __user *)arg, sizeof(irq_req)))
		return -EFAULT;

	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_irq_configure(io, action, &irq_req);
	mutex_unlock(&io->lock);
	return ret;
}

static unsigned int f3rp70_m3io_chrdev_cmd_width(unsigned int cmd)
{
	switch (cmd) {
	case M3IO_READ_DATA_B:
	case M3IO_WRITE_DATA_B:
	case M3IO_READ_REGISTER_B:
	case M3IO_WRITE_REGISTER_B:
		return F3RP70_M3IO_BYTE_BYTES;
	case M3IO_READ_DATA_L:
	case M3IO_WRITE_DATA_L:
	case M3IO_READ_REGISTER_L:
	case M3IO_WRITE_REGISTER_L:
		return F3RP70_M3IO_DWORD_BYTES;
	default:
		return F3RP70_BUS_WORD_BYTES;
	}
}

static bool f3rp70_m3io_chrdev_is_data_cmd(unsigned int cmd)
{
	return cmd == M3IO_READ_DATA || cmd == M3IO_WRITE_DATA ||
	       cmd == M3IO_READ_DATA_L || cmd == M3IO_WRITE_DATA_L ||
	       cmd == M3IO_READ_DATA_B || cmd == M3IO_WRITE_DATA_B;
}

static long f3rp70_m3io_chrdev_data_ioctl(struct f3rp70_m3io *io,
					  unsigned int cmd, unsigned long arg)
{
	struct f3rp70_bus_module_info mod;
	struct m3io_data data;
	unsigned int width, max_inline;
	bool is_write;
	int ret;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	is_write = cmd == M3IO_WRITE_DATA || cmd == M3IO_WRITE_DATA_L ||
		   cmd == M3IO_WRITE_DATA_B;
	width = f3rp70_m3io_chrdev_cmd_width(cmd);
	max_inline = sizeof(data.u.bdata) / width;

	mutex_lock(&io->lock);
	if (io->removing) {
		ret = -ENODEV;
	} else {
		/*
		 * Keep inline-limit validation inside check_register so 4.14
		 * error precedence holds: unit/slot/no-module > count >
		 * 16/width > regnm == 0 > count == 0.
		 */
		ret = __f3rp70_m3io_access_check_register(io, data.unit,
							  data.slot, width,
							  data.first,
							  data.count,
							  data.count <= max_inline,
							  &mod);
		if (!ret)
			ret = __f3rp70_m3io_access_transfer_register(io, &mod,
								     width,
								     data.first,
								     data.count,
								     is_write,
								     data.u.bdata);
	}
	mutex_unlock(&io->lock);

	if (!ret && !is_write &&
	    copy_to_user((void __user *)arg, &data, sizeof(data)))
		return -EFAULT;

	return ret;
}

static bool f3rp70_m3io_chrdev_is_register_cmd(unsigned int cmd)
{
	return cmd == M3IO_READ_REGISTER || cmd == M3IO_WRITE_REGISTER ||
	       cmd == M3IO_READ_REGISTER_L || cmd == M3IO_WRITE_REGISTER_L ||
	       cmd == M3IO_READ_REGISTER_B || cmd == M3IO_WRITE_REGISTER_B;
}

static long f3rp70_m3io_chrdev_register_ioctl(struct f3rp70_m3io *io,
					      unsigned int cmd,
					      unsigned long arg)
{
	struct f3rp70_bus_module_info mod;
	struct m3io_register reg;
	unsigned int width;
	bool is_write;
	size_t bytes;
	void *kbuf;
	int ret;

	if (copy_from_user(&reg, (void __user *)arg, sizeof(reg)))
		return -EFAULT;

	is_write = cmd == M3IO_WRITE_REGISTER ||
		   cmd == M3IO_WRITE_REGISTER_L ||
		   cmd == M3IO_WRITE_REGISTER_B;
	width = f3rp70_m3io_chrdev_cmd_width(cmd);

	mutex_lock(&io->lock);
	ret = io->removing ? -ENODEV :
	      __f3rp70_m3io_access_check_register(io, reg.unit, reg.slot, width,
						  reg.first, reg.count,
						  reg.buf_ptr != 0, &mod);
	mutex_unlock(&io->lock);
	if (ret)
		return ret;

	bytes = (size_t)reg.count * width;
	kbuf = kvmalloc(bytes, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	if (is_write && copy_from_user(kbuf, u64_to_user_ptr((u64)reg.buf_ptr),
				       bytes)) {
		ret = -EFAULT;
		goto out_free;
	}

	mutex_lock(&io->lock);
	if (io->removing) {
		ret = -ENODEV;
	} else {
		ret = __f3rp70_m3io_access_check_register(io, reg.unit,
							  reg.slot, width,
							  reg.first, reg.count,
							  true, &mod);
		if (!ret)
			ret = __f3rp70_m3io_access_transfer_register(io, &mod,
								     width,
								     reg.first,
								     reg.count,
								     is_write,
								     kbuf);
	}
	mutex_unlock(&io->lock);

	if (!ret && !is_write &&
	    copy_to_user(u64_to_user_ptr((u64)reg.buf_ptr), kbuf, bytes))
		ret = -EFAULT;

out_free:
	kvfree(kbuf);
	return ret;
}

static int f3rp70_m3io_chrdev_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct f3rp70_m3io *io = container_of(misc, struct f3rp70_m3io, misc);
	int ret = 0;

	mutex_lock(&io->lock);
	if (io->removing) {
		ret = -ENODEV;
	} else {
		kref_get(&io->ref);
		file->private_data = io;
	}
	mutex_unlock(&io->lock);
	return ret;
}

static int f3rp70_m3io_chrdev_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3io *io = file->private_data;

	kref_put(&io->ref, __f3rp70_m3io_driver_free);
	return 0;
}

static long f3rp70_m3io_chrdev_ioctl(struct file *file, unsigned int cmd,
				     unsigned long arg)
{
	struct f3rp70_m3io *io = file->private_data;
	long ret;

	if (f3rp70_m3io_chrdev_is_register_cmd(cmd)) {
		ret = f3rp70_m3io_chrdev_register_ioctl(io, cmd, arg);
	} else if (f3rp70_m3io_chrdev_is_data_cmd(cmd)) {
		ret = f3rp70_m3io_chrdev_data_ioctl(io, cmd, arg);
	} else if (__f3rp70_m3io_dma_is_cmd(cmd)) {
		ret = __f3rp70_m3io_dma_ioctl(io, cmd, arg);
	} else if (cmd == M3IO_STORE_SRAM || cmd == M3IO_RESTORE_SRAM) {
		ret = f3rp70_m3io_chrdev_sram_xfer(io, arg,
						   cmd == M3IO_RESTORE_SRAM);
	} else if (cmd == M3IO_READ_OUTPUT || cmd == M3IO_WRITE_OUTPUT ||
		   cmd == M3IO_WRITE_OUTPUT_POINT) {
		ret = f3rp70_m3io_chrdev_output_ioctl(io, cmd, arg);
	} else if (cmd == M3IO_READ_INPUT || cmd == M3IO_READ_INPUT_POINT) {
		ret = f3rp70_m3io_chrdev_input_ioctl(io, cmd, arg);
	} else if (cmd == M3IO_GET_MODULE_ADDRESS ||
		   cmd == M3IO_GET_MODULE_ID ||
		   cmd == M3IO_GET_MODULE_INFORMATION) {
		ret = f3rp70_m3io_chrdev_read_info(io, cmd, arg);
	} else if (cmd == M3IO_NOTIFY_READ_MODE ||
		   cmd == M3IO_NOTIFY_WRITE_MODE) {
		ret = f3rp70_m3io_chrdev_mode_ioctl(io, cmd, arg);
	} else if (cmd == M3IO_NOTIFY_ENABLE || cmd == M3IO_NOTIFY_DISABLE ||
		   cmd == M3IO_NOTIFY_MASK) {
		ret = f3rp70_m3io_chrdev_notify_ioctl(io, cmd, arg);
	} else {
		ret = _IOC_TYPE(cmd) == F3RP70_M3IO_MAGIC ?
		      -F3RP70_M3IO_ERR_BAD_IOCTL : -ENOTTY;
	}

	if (ret)
		dev_warn_ratelimited(io->dev, "I/O ioctl %#x failed: %ld\n",
				     cmd, ret);
	return ret;
}

const struct file_operations __f3rp70_m3io_chrdev_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_m3io_chrdev_open,
	.release = f3rp70_m3io_chrdev_release,
	.unlocked_ioctl = f3rp70_m3io_chrdev_ioctl,
};
