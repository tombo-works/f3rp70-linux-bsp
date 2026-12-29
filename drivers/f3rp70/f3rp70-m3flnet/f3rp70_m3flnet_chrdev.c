// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#include "f3rp70_m3flnet_internal.h"

static struct f3rp70_m3flnet *f3rp70_m3flnet_chrdev_from_file(struct file *file)
{
	return container_of(file->private_data, struct f3rp70_m3flnet, misc);
}

static void __user *f3rp70_m3flnet_chrdev_u32_to_ptr(u32 ptr)
{
	return (void __user *)(unsigned long)ptr;
}

static int f3rp70_m3flnet_chrdev_set_sys_no(struct f3rp70_m3flnet *flnet,
					    unsigned long arg)
{
	struct f3rp70_m3flnet_set_sys_no req;
	int ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	mutex_lock(&flnet->op_lock);
	ret = __f3rp70_m3flnet_io_set_sys_no_locked(flnet, req.flag,
						    req.sys_no_pos);
	mutex_unlock(&flnet->op_lock);
	return ret;
}

static int f3rp70_m3flnet_chrdev_set_node(struct f3rp70_m3flnet *flnet,
					  unsigned long arg)
{
	struct f3rp70_m3flnet_node_bitmap req;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0)
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	else
		ret = __f3rp70_m3flnet_io_write_refnode_locked(flnet,
							       (unsigned int)table_no,
							       req.words);
	mutex_unlock(&flnet->op_lock);
	return ret;
}

static int f3rp70_m3flnet_chrdev_get_bitmap(struct f3rp70_m3flnet *flnet,
					    unsigned int cmd,
					    unsigned long arg)
{
	struct f3rp70_m3flnet_node_bitmap req;
	int table_no;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	mutex_lock(&flnet->status_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no >= 0) {
		switch (cmd) {
		case F3RP70_M3FLNET_GET_NODE:
			memcpy(req.words, flnet->refnode[table_no],
			       sizeof(req.words));
			break;
		case F3RP70_M3FLNET_GET_OP:
			memcpy(req.words, flnet->link_sts[table_no].run,
			       sizeof(req.words));
			break;
		case F3RP70_M3FLNET_GET_ER:
			memcpy(req.words, flnet->link_sts[table_no].rdy,
			       sizeof(req.words));
			break;
		case F3RP70_M3FLNET_GET_NT:
			memcpy(req.words, flnet->link_sts[table_no].online,
			       sizeof(req.words));
			break;
		}
	}
	mutex_unlock(&flnet->status_lock);

	if (table_no < 0)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	if (copy_to_user((void __user *)arg, &req, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	return 0;
}

static int f3rp70_m3flnet_chrdev_set_cpu_field(struct f3rp70_m3flnet *flnet,
					       unsigned int cmd,
					       unsigned long arg)
{
	u16 val;
	int ret;

	if (copy_from_user(&val, (const void __user *)arg, sizeof(val)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	if (cmd == F3RP70_M3FLNET_SET_OP) {
		ret = f3rp70_m3flnet_table_validate_runstp(val);
		if (ret)
			return ret;
	} else if (cmd == F3RP70_M3FLNET_SET_ST) {
		ret = f3rp70_m3flnet_table_validate_almerr(val);
		if (ret)
			return ret;
	}

	mutex_lock(&flnet->op_lock);
	mutex_lock(&flnet->status_lock);
	if (cmd == F3RP70_M3FLNET_SET_OP)
		flnet->cpusts.runstp = val;
	else if (cmd == F3RP70_M3FLNET_SET_ST)
		flnet->cpusts.almerr = val;
	else
		flnet->cpusts.errcode = val & F3RP70_M3FLNET_ERRCODE_LOW_MASK;
	mutex_unlock(&flnet->status_lock);

	ret = __f3rp70_m3flnet_io_write_cpu_status_locked(flnet);
	mutex_unlock(&flnet->op_lock);
	return ret;
}

static int f3rp70_m3flnet_chrdev_refresh_start(struct f3rp70_m3flnet *flnet,
					       bool ms_mode, unsigned long arg)
{
	s32 period;
	bool wake = false;

	if (copy_from_user(&period, (const void __user *)arg, sizeof(period)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	period = __f3rp70_m3flnet_refresh_clamp_period(period, ms_mode);

	mutex_lock(&flnet->status_lock);
	if (flnet->ticks != period || flnet->ms_mode != ms_mode) {
		flnet->ticks = period;
		flnet->ms_mode = ms_mode;
		WRITE_ONCE(flnet->period_gen, flnet->period_gen + 1U);
		wake = true;
	}
	if (!flnet->started) {
		WRITE_ONCE(flnet->started, true);
		wake = true;
	}
	mutex_unlock(&flnet->status_lock);
	if (wake)
		wake_up(&flnet->start_wq);
	return 0;
}

/* Drain one non-target data node from the FL-net receive queue under op_lock. */
static int f3rp70_m3flnet_chrdev_skip_node_locked(struct f3rp70_m3flnet *flnet,
						  unsigned int table_no,
						  u16 node)
{
	const struct f3rp70_m3flnet_mod_state *mod = &flnet->mods[table_no];
	struct f3rp70_m3flnet_stninf stn;
	int ret;

	ret = __f3rp70_m3flnet_io_read_stninf_locked(flnet, table_no, node,
						     &stn);
	if (ret)
		return ret;
	if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod))
		return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
	if (f3rp70_m3flnet_table_stn_within_bounds(node, &stn,
						   F3RP70_M3FLNET_COM1_MAX_WORDS,
						   F3RP70_M3FLNET_COM2_MAX_WORDS))
		__f3rp70_m3flnet_io_cache_stninf_locked(flnet, table_no, node,
							&stn);
	return 0;
}

/* Fetch matched node's COM1/COM2 payload via FLC DMA and DPRAM under op_lock. */
static int f3rp70_m3flnet_chrdev_fetch_com_locked(struct f3rp70_m3flnet *flnet,
						  unsigned int table_no,
						  const struct f3rp70_m3flnet_read_com *req,
						  const struct f3rp70_m3flnet_stninf *stn,
						  bool is_com2,
						  unsigned int max_words,
						  u16 *kbuf, u16 *rd_num_out)
{
	const struct f3rp70_m3flnet_mod_state *mod = &flnet->mods[table_no];
	u16 addr_off = is_com2 ? stn->w_address : stn->l_address;
	u16 sz = is_com2 ? stn->w_size : stn->l_size;
	unsigned int flc_member = is_com2 ?
		F3RP70_M3FLNET_FLBUF_W_RG_OFF :
		F3RP70_M3FLNET_FLBUF_L_RL_OFF;
	u16 rd_num;
	int ret;

	/* Direct HW read validates against FLC bounds, not m3dev config. */
	if (sz && ((u32)addr_off + (u32)sz > max_words)) {
		if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod))
			return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
		return -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;
	}

	ret = __f3rp70_m3flnet_io_read_com_locked(flnet, table_no, is_com2,
						  addr_off, sz);

	if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod) && !ret)
		ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
	if (ret)
		return ret;

	if (f3rp70_m3flnet_table_stn_within_bounds(req->node, stn,
						   F3RP70_M3FLNET_COM1_MAX_WORDS,
						   F3RP70_M3FLNET_COM2_MAX_WORDS))
		__f3rp70_m3flnet_io_cache_stninf_locked(flnet, table_no,
							req->node, stn);

	/* Fixes legacy 4.14 readFLCom2_k bug (used l_size instead of w_size). */
	rd_num = (u16)min_t(u32, sz, req->num);
	if (rd_num) {
		unsigned int flc_off =
			f3rp70_m3flnet_table_flc_offset(table_no,
							flc_member +
							(unsigned int)addr_off *
							sizeof(u16));

		ret = __f3rp70_m3flnet_io_flc_read(flnet, flc_off, kbuf,
						   rd_num);
		if (ret)
			return ret;
	}

	*rd_num_out = rd_num;
	return 0;
}

static int f3rp70_m3flnet_chrdev_read_com(struct f3rp70_m3flnet *flnet,
					  bool is_com2, unsigned long arg)
{
	unsigned int max_words = is_com2 ? F3RP70_M3FLNET_COM2_MAX_WORDS :
					   F3RP70_M3FLNET_COM1_MAX_WORDS;
	struct f3rp70_m3flnet_read_com req;
	struct f3rp70_m3flnet_stninf stn;
	u16 *kbuf;
	u16 rd_num = 0;
	unsigned int drained = 0, empty_polls = 0, sts_count = 0;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	if (!req.node || req.node > F3RP70_M3FLNET_MAX_NODES ||
	    !req.num || req.num > max_words || !req.data_ptr)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	kbuf = kmalloc_array(req.num, sizeof(u16), GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0 || req.node == flnet->mods[table_no].myndno) {
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		goto out_unlock;
	}

	memset(&stn, 0, sizeof(stn));
	ret = -F3RP70_M3FLNET_ERR_NODATA;
	while (drained < F3RP70_M3FLNET_DIRECT_READ_MAX_DRAIN &&
	       empty_polls < F3RP70_M3FLNET_DIRECT_READ_MAX_EMPTY_POLLS) {
		const struct f3rp70_m3flnet_mod_state *mod =
			&flnet->mods[table_no];
		u16 next_node = 0;

		ret = __f3rp70_m3flnet_io_check_link_locked(flnet, mod);
		if (ret)
			goto out_unlock;

		ret = __f3rp70_m3flnet_io_read_next_node_locked(flnet, mod,
								&next_node);
		if (ret)
			goto out_unlock;

		if (next_node == F3RP70_M3FLNET_STATUS_NODE) {
			drained++;
			ret = __f3rp70_m3flnet_io_read_sts_locked(flnet,
								  (unsigned int)table_no,
								  NULL);
			if (ret)
				goto out_unlock;
			sts_count++;
			if (sts_count >=
			    F3RP70_M3FLNET_DIRECT_READ_MAX_STATUS_PASSES) {
				ret = -F3RP70_M3FLNET_ERR_NODATA;
				goto out_unlock;
			}
			continue;
		}

		if (next_node >= F3RP70_M3FLNET_MIN_NODE &&
		    next_node <= F3RP70_M3FLNET_MAX_NODES) {
			drained++;
			if (next_node == req.node) {
				ret = __f3rp70_m3flnet_io_read_stninf_locked(flnet,
									     (unsigned int)table_no,
									     next_node,
									     &stn);
				if (ret)
					goto out_unlock;
				break;
			}
			ret = f3rp70_m3flnet_chrdev_skip_node_locked(flnet,
								     (unsigned int)table_no,
								     next_node);
			if (ret)
				goto out_unlock;
		} else {
			/* Queue empty: never write spurious sprdend_ON. */
			empty_polls++;
			cond_resched();
		}
		ret = -F3RP70_M3FLNET_ERR_NODATA;
	}

	if (ret)
		goto out_unlock;

	ret = f3rp70_m3flnet_chrdev_fetch_com_locked(flnet,
						     (unsigned int)table_no,
						     &req, &stn, is_com2,
						     max_words, kbuf, &rd_num);

out_unlock:
	mutex_unlock(&flnet->op_lock);

	if (!ret && rd_num) {
		if (copy_to_user(f3rp70_m3flnet_chrdev_u32_to_ptr(req.data_ptr),
				 kbuf, (size_t)rd_num * sizeof(u16)))
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	}

	kfree(kbuf);
	return ret;
}

static int f3rp70_m3flnet_chrdev_read_com_status(struct f3rp70_m3flnet *flnet,
						 unsigned long arg)
{
	struct f3rp70_m3flnet_com_status req;
	struct f3rp70_m3flnet_flmbuf snap;
	unsigned int drained = 0, empty_polls = 0;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if (!req.data_ptr)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0) {
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		goto out_unlock;
	}

	ret = -F3RP70_M3FLNET_ERR_NODATA;
	while (drained < F3RP70_M3FLNET_DIRECT_READ_MAX_DRAIN &&
	       empty_polls < F3RP70_M3FLNET_DIRECT_READ_MAX_EMPTY_POLLS) {
		const struct f3rp70_m3flnet_mod_state *mod =
			&flnet->mods[table_no];
		u16 next_node = 0;

		ret = __f3rp70_m3flnet_io_check_link_locked(flnet, mod);
		if (ret)
			goto out_unlock;

		ret = __f3rp70_m3flnet_io_read_next_node_locked(flnet, mod,
								&next_node);
		if (ret)
			goto out_unlock;

		if (next_node == F3RP70_M3FLNET_STATUS_NODE) {
			ret = __f3rp70_m3flnet_io_read_sts_locked(flnet,
								  (unsigned int)table_no,
								  &snap);
			break;
		}

		if (next_node >= F3RP70_M3FLNET_MIN_NODE &&
		    next_node <= F3RP70_M3FLNET_MAX_NODES) {
			drained++;
			ret = f3rp70_m3flnet_chrdev_skip_node_locked(flnet,
								     (unsigned int)table_no,
								     next_node);
			if (ret)
				goto out_unlock;
		} else {
			empty_polls++;
			cond_resched();
		}
		ret = -F3RP70_M3FLNET_ERR_NODATA;
	}

out_unlock:
	mutex_unlock(&flnet->op_lock);

	if (!ret) {
		if (copy_to_user(f3rp70_m3flnet_chrdev_u32_to_ptr(req.data_ptr),
				 &snap, sizeof(snap)))
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	}
	return ret;
}

static int f3rp70_m3flnet_chrdev_write_com(struct f3rp70_m3flnet *flnet,
					   unsigned long arg)
{
	struct f3rp70_m3flnet_write_com req;
	struct f3rp70_m3flnet_myinf myinf;
	u16 *rel_buf = NULL;
	u16 *reg_buf = NULL;
	u32 copy_reln, copy_regn;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if (req.reln > F3RP70_M3FLNET_COM1_MAX_WORDS ||
	    req.regn > F3RP70_M3FLNET_COM2_MAX_WORDS)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	/* Copy caller payload before op_lock so fresh myinf updates transmit immediately. */
	if (req.reln) {
		if (!req.rel_ptr)
			return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
		rel_buf = kmalloc_array(req.reln, sizeof(u16), GFP_KERNEL);
		if (!rel_buf)
			return -ENOMEM;
		if (copy_from_user(rel_buf,
				   f3rp70_m3flnet_chrdev_u32_to_ptr(req.rel_ptr),
				   (size_t)req.reln * sizeof(u16))) {
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
			goto out_free;
		}
	}

	if (req.regn) {
		if (!req.reg_ptr) {
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
			goto out_free;
		}
		reg_buf = kmalloc_array(req.regn, sizeof(u16), GFP_KERNEL);
		if (!reg_buf) {
			ret = -ENOMEM;
			goto out_free;
		}
		if (copy_from_user(reg_buf,
				   f3rp70_m3flnet_chrdev_u32_to_ptr(req.reg_ptr),
				   (size_t)req.regn * sizeof(u16))) {
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
			goto out_free;
		}
	}

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0) {
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		goto out_unlock;
	}

	ret = __f3rp70_m3flnet_io_check_link_locked(flnet,
						    &flnet->mods[table_no]);
	if (ret)
		goto out_unlock;

	ret = __f3rp70_m3flnet_io_refresh_myinf_locked(flnet,
						       (unsigned int)table_no,
						       &myinf, NULL);
	if (ret)
		goto out_unlock;

	copy_reln = min_t(u32, req.reln, myinf.l_size);
	copy_regn = min_t(u32, req.regn, myinf.w_size);

	{
		unsigned int rel_flc =
			f3rp70_m3flnet_table_flc_offset((unsigned int)table_no,
							F3RP70_M3FLNET_FLBUF_L_RL_OFF +
							(unsigned int)myinf.l_address *
							sizeof(u16));
		unsigned int reg_flc =
			f3rp70_m3flnet_table_flc_offset((unsigned int)table_no,
							F3RP70_M3FLNET_FLBUF_W_RG_OFF +
							(unsigned int)myinf.w_address *
							sizeof(u16));

		if (copy_reln) {
			if ((u32)myinf.l_address + copy_reln >
			    F3RP70_M3FLNET_COM1_MAX_WORDS) {
				ret = -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;
				goto out_unlock;
			}
			ret = __f3rp70_m3flnet_io_flc_write(flnet, rel_flc,
							    rel_buf, copy_reln);
			if (ret)
				goto out_unlock;
		}

		if (copy_regn) {
			if ((u32)myinf.w_address + copy_regn >
			    F3RP70_M3FLNET_COM2_MAX_WORDS) {
				ret = -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;
				goto out_unlock;
			}
			ret = __f3rp70_m3flnet_io_flc_write(flnet, reg_flc,
							    reg_buf, copy_regn);
			if (ret)
				goto out_unlock;
		}

		ret = __f3rp70_m3flnet_io_write_flcom12_locked(flnet,
							       (unsigned int)table_no,
							       copy_reln,
							       rel_flc,
							       copy_regn,
							       reg_flc,
							       false);
	}

out_unlock:
	mutex_unlock(&flnet->op_lock);
out_free:
	kfree(reg_buf);
	kfree(rel_buf);
	return ret;
}

static int f3rp70_m3flnet_chrdev_write_com_status(struct f3rp70_m3flnet *flnet,
						  unsigned long arg)
{
	struct f3rp70_m3flnet_com_status req;
	struct f3rp70_m3flnet_mysts mysts;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if (!req.data_ptr)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	if (copy_from_user(&mysts,
			   f3rp70_m3flnet_chrdev_u32_to_ptr(req.data_ptr),
			   sizeof(mysts)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0)
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
	else
		ret = __f3rp70_m3flnet_io_write_com_status_locked(flnet,
								  (unsigned int)table_no,
								  &mysts);
	mutex_unlock(&flnet->op_lock);
	return ret;
}

static int f3rp70_m3flnet_chrdev_node_read_com(struct f3rp70_m3flnet *flnet,
					       bool is_com2, unsigned long arg)
{
	unsigned int max_words = is_com2 ? F3RP70_M3FLNET_COM2_MAX_WORDS :
					   F3RP70_M3FLNET_COM1_MAX_WORDS;
	struct f3rp70_m3flnet_read_com req;
	u16 *kbuf;
	u16 addr_off = 0, sz = 0, rd_num = 0;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if (!req.data_ptr || !req.node ||
	    req.node > F3RP70_M3FLNET_MAX_NODES ||
	    !req.num || req.num > max_words)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	kbuf = kmalloc_array(req.num, sizeof(u16), GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0) {
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		goto out_unlock;
	}

	{
		const struct f3rp70_m3flnet_mod_state *mod =
			&flnet->mods[table_no];

		if (!mod->myndno || mod->myndno > F3RP70_M3FLNET_MAX_NODES) {
			ret = -F3RP70_M3FLNET_ERR_NOLINK;
			goto out_unlock;
		}

		if (mod->myndno == req.node) {
			addr_off = is_com2 ? mod->myinf.w_address :
					     mod->myinf.l_address;
			sz = is_com2 ? mod->myinf.w_size : mod->myinf.l_size;
		} else {
			const struct f3rp70_m3flnet_stninf *stn;

			mutex_lock(&flnet->status_lock);
			stn = &flnet->stninf[table_no][req.node - 1U];
			addr_off = is_com2 ? stn->w_address : stn->l_address;
			sz = is_com2 ? stn->w_size : stn->l_size;
			mutex_unlock(&flnet->status_lock);
		}
	}

	if (!sz) {
		ret = -F3RP70_M3FLNET_ERR_NODATA;
		goto out_unlock;
	}

	/* Guard against cross-system m3dev link device aliasing. */
	if ((u32)addr_off >= max_words || (u32)addr_off + (u32)sz > max_words) {
		ret = -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;
		goto out_unlock;
	}

	rd_num = (u16)min_t(u32, req.num, sz);
	if (is_com2) {
		s32 wno = f3rp70_m3flnet_table_link_reg_no((u8)req.sys_no,
							   addr_off);

		ret = __f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet, true,
							       false, wno,
							       rd_num, kbuf);
	} else {
		s32 lno = f3rp70_m3flnet_table_link_relay_no((u8)req.sys_no,
							     addr_off);

		ret = __f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet, false,
							       false, lno,
							       rd_num, kbuf);
	}
	if (ret)
		rd_num = 0;

out_unlock:
	mutex_unlock(&flnet->op_lock);

	if (!ret && rd_num) {
		if (copy_to_user(f3rp70_m3flnet_chrdev_u32_to_ptr(req.data_ptr),
				 kbuf, (size_t)rd_num * sizeof(u16)))
			ret = -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	}

	kfree(kbuf);
	return ret;
}

static int f3rp70_m3flnet_chrdev_node_write_com(struct f3rp70_m3flnet *flnet,
						bool is_com2, unsigned long arg)
{
	unsigned int max_words = is_com2 ? F3RP70_M3FLNET_COM2_MAX_WORDS :
					   F3RP70_M3FLNET_COM1_MAX_WORDS;
	struct f3rp70_m3flnet_write_node_com req;
	u16 *kbuf;
	int table_no, ret;

	if (copy_from_user(&req, (const void __user *)arg, sizeof(req)))
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	if (!req.data_ptr || !req.num || req.num > max_words)
		return -F3RP70_M3FLNET_ERR_INVALID_NUMBER;

	kbuf = kmalloc_array(req.num, sizeof(u16), GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	/* Fixes legacy 4.14 bug that continued writing after copy_from_user error. */
	if (copy_from_user(kbuf,
			   f3rp70_m3flnet_chrdev_u32_to_ptr(req.data_ptr),
			   (size_t)req.num * sizeof(u16))) {
		kfree(kbuf);
		return -F3RP70_M3FLNET_ERR_INTERNAL_ERROR;
	}

	mutex_lock(&flnet->op_lock);
	table_no = __f3rp70_m3flnet_io_find_sys_locked(flnet, req.sys_no);
	if (table_no < 0) {
		ret = -F3RP70_M3FLNET_ERR_INVALID_NUMBER;
		goto out_unlock;
	}

	{
		const struct f3rp70_m3flnet_mod_state *mod =
			&flnet->mods[table_no];
		u16 addr_off = is_com2 ? mod->myinf.w_address :
					 mod->myinf.l_address;
		u16 sz = is_com2 ? mod->myinf.w_size : mod->myinf.l_size;
		u32 wr_num;

		if (!mod->myndno || mod->myndno > F3RP70_M3FLNET_MAX_NODES) {
			ret = -F3RP70_M3FLNET_ERR_NOLINK;
			goto out_unlock;
		}
		if (!sz) {
			ret = -F3RP70_M3FLNET_ERR_NODATA;
			goto out_unlock;
		}
		if ((u32)addr_off >= max_words ||
		    (u32)addr_off + (u32)sz > max_words) {
			ret = -F3RP70_M3FLNET_ERR_ASSIGN_ERROR;
			goto out_unlock;
		}

		wr_num = min_t(u32, req.num, sz);
		if (is_com2) {
			s32 wno = f3rp70_m3flnet_table_link_reg_no((u8)req.sys_no,
								   addr_off);

			ret = __f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet,
								       true,
								       true,
								       wno,
								       (s32)wr_num,
								       kbuf);
		} else {
			s32 lno = f3rp70_m3flnet_table_link_relay_no((u8)req.sys_no,
								     addr_off);

			ret = __f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet,
								       false,
								       true,
								       lno,
								       (s32)wr_num,
								       kbuf);
		}
	}

out_unlock:
	mutex_unlock(&flnet->op_lock);
	kfree(kbuf);
	return ret;
}

static long f3rp70_m3flnet_chrdev_ioctl(struct file *file, unsigned int cmd,
					unsigned long arg)
{
	struct f3rp70_m3flnet *flnet = f3rp70_m3flnet_chrdev_from_file(file);

	switch (cmd) {
	case F3RP70_M3FLNET_SET_SYS_NO:
		return f3rp70_m3flnet_chrdev_set_sys_no(flnet, arg);
	case F3RP70_M3FLNET_SET_NODE:
		return f3rp70_m3flnet_chrdev_set_node(flnet, arg);
	case F3RP70_M3FLNET_GET_NODE:
	case F3RP70_M3FLNET_GET_OP:
	case F3RP70_M3FLNET_GET_ER:
	case F3RP70_M3FLNET_GET_NT:
		return f3rp70_m3flnet_chrdev_get_bitmap(flnet, cmd, arg);
	case F3RP70_M3FLNET_SET_OP:
	case F3RP70_M3FLNET_SET_ER:
	case F3RP70_M3FLNET_SET_ST:
		return f3rp70_m3flnet_chrdev_set_cpu_field(flnet, cmd, arg);
	case F3RP70_M3FLNET_LINK_REFRESH_START:
		return f3rp70_m3flnet_chrdev_refresh_start(flnet, false, arg);
	case F3RP70_M3FLNET_LINK_REFRESH_MS_START:
		return f3rp70_m3flnet_chrdev_refresh_start(flnet, true, arg);
	case F3RP70_M3FLNET_READ_COM1:
		return f3rp70_m3flnet_chrdev_read_com(flnet, false, arg);
	case F3RP70_M3FLNET_READ_COM2:
		return f3rp70_m3flnet_chrdev_read_com(flnet, true, arg);
	case F3RP70_M3FLNET_READ_COM_STATUS:
		return f3rp70_m3flnet_chrdev_read_com_status(flnet, arg);
	case F3RP70_M3FLNET_WRITE_COM:
		return f3rp70_m3flnet_chrdev_write_com(flnet, arg);
	case F3RP70_M3FLNET_WRITE_COM_STATUS:
		return f3rp70_m3flnet_chrdev_write_com_status(flnet, arg);
	case F3RP70_M3FLNET_NODE_READ_COM1:
		return f3rp70_m3flnet_chrdev_node_read_com(flnet, false, arg);
	case F3RP70_M3FLNET_NODE_READ_COM2:
		return f3rp70_m3flnet_chrdev_node_read_com(flnet, true, arg);
	case F3RP70_M3FLNET_NODE_WRITE_COM1:
		return f3rp70_m3flnet_chrdev_node_write_com(flnet, false, arg);
	case F3RP70_M3FLNET_NODE_WRITE_COM2:
		return f3rp70_m3flnet_chrdev_node_write_com(flnet, true, arg);
	default:
		return -F3RP70_M3FLNET_ERR_INVALID_FUNC;
	}
}

const struct file_operations __f3rp70_m3flnet_chrdev_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = f3rp70_m3flnet_chrdev_ioctl,
	.llseek = noop_llseek,
};
