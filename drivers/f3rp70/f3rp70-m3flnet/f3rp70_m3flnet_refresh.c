// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/errno.h>
#include <linux/kthread.h>
#include <linux/ktime.h>
#include <linux/param.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <linux/wait.h>

#include "f3rp70_m3flnet_internal.h"

int __f3rp70_m3flnet_refresh_clamp_period(int period, bool ms_mode)
{
	int max_period = ms_mode ? F3RP70_M3FLNET_MAX_PERIOD_MS :
				   (F3RP70_M3FLNET_MAX_PERIOD_SEC * HZ);

	if (period < 1)
		return 1;
	if (period > max_period)
		return max_period;
	return period;
}

static void f3rp70_m3flnet_refresh_sync_link_cfg(struct f3rp70_m3flnet *flnet,
						 struct f3rp70_m3flnet_mod_state *mod)
{
	u16 relay_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT] = { 0 };
	u16 reg_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT] = { 0 };

	if (!mod->sys_no || mod->sys_no > F3RP70_M3DEV_LINK_SYSTEM_COUNT)
		return;

	if (__f3rp70_m3flnet_io_m3dev_get_link_config_locked(flnet, relay_cnt,
							     reg_cnt) == 0) {
		mod->ldevsiz = relay_cnt[mod->sys_no - 1U] /
			       F3RP70_M3FLNET_BITS_PER_WORD;
		mod->wdevsiz = reg_cnt[mod->sys_no - 1U];
	}
}

static int f3rp70_m3flnet_refresh_in_locked(struct f3rp70_m3flnet *flnet,
					    unsigned int table_no)
{
	struct f3rp70_m3flnet_mod_state *mod = &flnet->mods[table_no];
	u16 rdstn[F3RP70_M3FLNET_NODE_WORDS] = { 0 };
	unsigned int iters;
	int ret;

	ret = __f3rp70_m3flnet_io_check_link_locked(flnet, mod);
	if (ret)
		return ret;

	/* Track dynamic M3DEV_SET_LINK_CONFIG updates without re-calling SET_SYS_NO. */
	f3rp70_m3flnet_refresh_sync_link_cfg(flnet, mod);

	for (iters = 0; iters <= F3RP70_M3FLNET_STATUS_NODE; iters++) {
		struct f3rp70_m3flnet_stninf stn;
		unsigned int flc_off;
		u16 next_node = 0;

		ret = __f3rp70_m3flnet_io_read_next_node_locked(flnet, mod,
								&next_node);
		if (ret)
			return ret;
		if (!next_node)
			return 0;
		if (f3rp70_m3flnet_table_visited_test_set(rdstn, next_node))
			return 0;

		if (next_node == F3RP70_M3FLNET_STATUS_NODE) {
			ret = __f3rp70_m3flnet_io_read_sts_locked(flnet,
								  table_no,
								  NULL);
			if (ret)
				return ret;
			continue;
		}

		ret = __f3rp70_m3flnet_io_read_stninf_locked(flnet, table_no,
							     next_node, &stn);
		if (ret)
			return ret;

		/*
		 * Bounds-check against both m3dev link size and FLC capacity,
		 * never cache rejected STNINF, and skip transfer after sprdend_ON.
		 */
		if (!f3rp70_m3flnet_table_stn_within_bounds(next_node, &stn,
							    mod->ldevsiz,
							    mod->wdevsiz)) {
			__f3rp70_m3flnet_io_cache_stninf_locked(flnet, table_no,
								next_node,
								NULL);
			if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod))
				return -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
			continue;
		}

		ret = __f3rp70_m3flnet_io_read_com_locked(flnet, table_no,
							  false, stn.l_address,
							  stn.l_size);
		if (!ret)
			ret = __f3rp70_m3flnet_io_read_com_locked(flnet,
								  table_no,
								  true,
								  stn.w_address,
								  stn.w_size);

		/*
		 * Always attempt sprdend_ON after reading a node frame so the
		 * module resets fragment state even when a mid-frame DMA fails;
		 * cache stninf only after both transfers and sprdend_ON succeed.
		 */
		if (__f3rp70_m3flnet_io_sprdend_on_locked(flnet, mod) && !ret)
			ret = -F3RP70_M3FLNET_ERR_IOBUS_ERROR;
		if (ret)
			return ret;

		__f3rp70_m3flnet_io_cache_stninf_locked(flnet, table_no,
							next_node, &stn);

		if (stn.w_size) {
			flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
								  F3RP70_M3FLNET_FLBUF_W_RG_OFF +
								  (unsigned int)stn.w_address *
								  sizeof(u16));
			if (__f3rp70_m3flnet_io_flc_read(flnet, flc_off,
							 flnet->w_bounce,
							 stn.w_size) == 0) {
				s32 wno = f3rp70_m3flnet_table_link_reg_no(mod->sys_no,
									   stn.w_address);

				(void)__f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet,
									       true,
									       true,
									       wno,
									       stn.w_size,
									       flnet->w_bounce);
			}
		}

		if (stn.l_size) {
			flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
								  F3RP70_M3FLNET_FLBUF_L_RL_OFF +
								  (unsigned int)stn.l_address *
								  sizeof(u16));
			if (__f3rp70_m3flnet_io_flc_read(flnet, flc_off,
							 flnet->l_bounce,
							 stn.l_size) == 0) {
				s32 lno = f3rp70_m3flnet_table_link_relay_no(mod->sys_no,
									     stn.l_address);

				(void)__f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet,
									       false,
									       true,
									       lno,
									       stn.l_size,
									       flnet->l_bounce);
			}
		}
	}
	return 0;
}

static void f3rp70_m3flnet_refresh_out_locked(struct f3rp70_m3flnet *flnet,
					      unsigned int table_no)
{
	const struct f3rp70_m3flnet_mod_state *mod = &flnet->mods[table_no];
	struct f3rp70_m3flnet_myinf myinf = mod->myinf;
	unsigned int rel_flc_off, reg_flc_off;
	u32 reln = 0, regn = 0;
	int ret;

	ret = __f3rp70_m3flnet_io_check_link_locked(flnet, mod);
	if (ret == 0) {
		rel_flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
							      F3RP70_M3FLNET_FLBUF_L_RL_OFF +
							      (unsigned int)myinf.l_address *
							      sizeof(u16));
		reg_flc_off = f3rp70_m3flnet_table_flc_offset(table_no,
							      F3RP70_M3FLNET_FLBUF_W_RG_OFF +
							      (unsigned int)myinf.w_address *
							      sizeof(u16));

		if (myinf.w_size &&
		    (u32)myinf.w_address + (u32)myinf.w_size <=
		    F3RP70_M3FLNET_COM2_MAX_WORDS) {
			s32 wno = f3rp70_m3flnet_table_link_reg_no(mod->sys_no,
								   myinf.w_address);

			if (__f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet, true,
								     false, wno,
								     myinf.w_size,
								     flnet->w_bounce) == 0 &&
			    __f3rp70_m3flnet_io_flc_write(flnet, reg_flc_off,
							  flnet->w_bounce,
							  myinf.w_size) == 0)
				regn = myinf.w_size;
		}

		if (myinf.l_size &&
		    (u32)myinf.l_address + (u32)myinf.l_size <=
		    F3RP70_M3FLNET_COM1_MAX_WORDS) {
			s32 lno = f3rp70_m3flnet_table_link_relay_no(mod->sys_no,
								     myinf.l_address);

			if (__f3rp70_m3flnet_io_m3dev_rw_link_locked(flnet,
								     false,
								     false, lno,
								     myinf.l_size,
								     flnet->l_bounce) == 0 &&
			    __f3rp70_m3flnet_io_flc_write(flnet, rel_flc_off,
							  flnet->l_bounce,
							  myinf.l_size) == 0)
				reln = myinf.l_size;
		}

		ret = __f3rp70_m3flnet_io_write_flcom12_locked(flnet, table_no,
							       reln,
							       rel_flc_off,
							       regn,
							       reg_flc_off,
							       true);
		if (ret && ret != -F3RP70_M3FLNET_ERR_NOLINK)
			pr_warn_ratelimited("f3rp70-m3flnet: refresh_out write_flcom12 failed sys=%u err=%d\n",
					    mod->sys_no, ret);
	}

	ret = __f3rp70_m3flnet_io_write_com_status_locked(flnet, table_no,
							  &flnet->cpusts);
	if (ret && ret != -F3RP70_M3FLNET_ERR_NOLINK)
		pr_warn_ratelimited("f3rp70-m3flnet: refresh_out write_com_status failed sys=%u err=%d\n",
				    mod->sys_no, ret);
}

static void f3rp70_m3flnet_refresh_cycle(struct f3rp70_m3flnet *flnet)
{
	ktime_t start;
	s64 elapsed_us;
	unsigned int table_no;
	int ret;

	mutex_lock(&flnet->op_lock);
	if (!flnet->modnum) {
		mutex_unlock(&flnet->op_lock);
		return;
	}

	start = ktime_get();
	if (flnet->modnum == 1U)
		table_no = 0;
	else
		table_no = flnet->active_table == 0U ? 1U : 0U;
	flnet->active_table = table_no;

	ret = f3rp70_m3flnet_refresh_in_locked(flnet, table_no);
	if (ret && ret != -F3RP70_M3FLNET_ERR_NOLINK)
		pr_warn_ratelimited("f3rp70-m3flnet: refresh_in failed sys=%u err=%d\n",
				    flnet->mods[table_no].sys_no, ret);
	f3rp70_m3flnet_refresh_out_locked(flnet, table_no);

	elapsed_us = ktime_us_delta(ktime_get(), start);
	if (elapsed_us < 0)
		elapsed_us = 0;
	mutex_lock(&flnet->status_lock);
	flnet->mods[table_no].rfrs_time_us = (u32)elapsed_us;
	mutex_unlock(&flnet->status_lock);

	mutex_unlock(&flnet->op_lock);
}

int __f3rp70_m3flnet_refresh_thread(void *data)
{
	struct f3rp70_m3flnet *flnet = data;

	while (!kthread_should_stop()) {
		bool started, ms_mode;
		int ticks;
		u32 gen;

		wait_event_idle(flnet->start_wq,
				READ_ONCE(flnet->started) ||
				kthread_should_stop());
		if (kthread_should_stop())
			break;

		mutex_lock(&flnet->status_lock);
		started = flnet->started;
		ms_mode = flnet->ms_mode;
		ticks = flnet->ticks;
		gen = READ_ONCE(flnet->period_gen);
		mutex_unlock(&flnet->status_lock);
		if (!started)
			continue;

		f3rp70_m3flnet_refresh_cycle(flnet);

		ticks = __f3rp70_m3flnet_refresh_clamp_period(ticks, ms_mode);
		if (ms_mode)
			wait_event_interruptible_hrtimeout(flnet->start_wq,
							   kthread_should_stop() ||
							   READ_ONCE(flnet->period_gen) != gen,
							   ms_to_ktime(ticks));
		else
			wait_event_idle_timeout(flnet->start_wq,
						kthread_should_stop() ||
						READ_ONCE(flnet->period_gen) != gen,
						(unsigned long)ticks);
	}
	return 0;
}
