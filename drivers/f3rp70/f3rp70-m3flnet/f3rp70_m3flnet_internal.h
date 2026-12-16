/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_M3FLNET_INTERNAL_H
#define F3RP70_M3FLNET_INTERNAL_H

#include <linux/build_bug.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/types.h>
#include <linux/wait.h>

#include "f3rp70_bus.h"
#include "f3rp70_m3dev.h"
#include "f3rp70_m3flnet_regs.h"
#include "f3rp70_m3flnet_table.h"
#include "f3rp70_m3flnet_uapi.h"

struct task_struct;

/* Verify ARM32 binary ABI sizes, wire layouts, ioctls, and FLC DPRAM contract. */
static_assert(F3RP70_M3FLNET_FLC_SIZE == F3RP70_BUS_DMA_FLC_SIZE);
static_assert(F3RP70_M3FLNET_SLOT_COUNT == F3RP70_BUS_SLOTS);
static_assert(sizeof(struct f3rp70_m3flnet_myinf) == F3RP70_M3FLNET_MYINF_SIZE);
static_assert(sizeof(struct f3rp70_m3flnet_stninf) == F3RP70_M3FLNET_STNINF_SIZE);
static_assert(F3RP70_M3FLNET_FLBUF_STNINF_OFF +
	      (F3RP70_M3FLNET_STATUS_NODE + 1U) * F3RP70_M3FLNET_STNINF_SIZE ==
	      F3RP70_M3FLNET_FLC_SYS_STRIDE);
static_assert(sizeof(struct f3rp70_m3flnet_mysts) == 8);
static_assert(sizeof(struct f3rp70_m3flnet_flmbuf) == 128);
static_assert(sizeof(struct f3rp70_m3flnet_set_sys_no) == 20);
static_assert(sizeof(struct f3rp70_m3flnet_node_bitmap) == 36);
static_assert(sizeof(struct f3rp70_m3flnet_read_com) == 16);
static_assert(sizeof(struct f3rp70_m3flnet_com_status) == 8);
static_assert(sizeof(struct f3rp70_m3flnet_write_com) == 20);
static_assert(sizeof(struct f3rp70_m3flnet_write_node_com) == 12);
static_assert(F3RP70_M3FLNET_SET_SYS_NO == 0x40146640U);
static_assert(F3RP70_M3FLNET_SET_NODE == 0x40246641U);
static_assert(F3RP70_M3FLNET_GET_NODE == 0x80246642U);
static_assert(F3RP70_M3FLNET_SET_OP == 0x40026643U);
static_assert(F3RP70_M3FLNET_GET_OP == 0x80246644U);
static_assert(F3RP70_M3FLNET_SET_ER == 0x40026645U);
static_assert(F3RP70_M3FLNET_GET_ER == 0x80246646U);
static_assert(F3RP70_M3FLNET_SET_ST == 0x40026647U);
static_assert(F3RP70_M3FLNET_GET_NT == 0x80246648U);
static_assert(F3RP70_M3FLNET_LINK_REFRESH_START == 0xc0046649U);
static_assert(F3RP70_M3FLNET_READ_COM1 == 0x8010664aU);
static_assert(F3RP70_M3FLNET_READ_COM2 == 0x8010664bU);
static_assert(F3RP70_M3FLNET_READ_COM_STATUS == 0x8008664cU);
static_assert(F3RP70_M3FLNET_WRITE_COM == 0x4014664dU);
static_assert(F3RP70_M3FLNET_WRITE_COM_STATUS == 0x4008664eU);
static_assert(F3RP70_M3FLNET_NODE_READ_COM1 == 0x40106650U);
static_assert(F3RP70_M3FLNET_NODE_READ_COM2 == 0x40106651U);
static_assert(F3RP70_M3FLNET_NODE_WRITE_COM1 == 0x400c6652U);
static_assert(F3RP70_M3FLNET_NODE_WRITE_COM2 == 0x400c6653U);
static_assert(F3RP70_M3FLNET_LINK_REFRESH_MS_START == 0xc0046654U);

#define F3RP70_M3FLNET_DEFAULT_TICKS	10
/* Cap refresh period at 60 s in both ms mode and jiffies mode to prevent stalls. */
#define F3RP70_M3FLNET_MAX_PERIOD_SEC	60
#define F3RP70_M3FLNET_MAX_PERIOD_MS	(F3RP70_M3FLNET_MAX_PERIOD_SEC * 1000)

struct f3rp70_m3flnet_mod_state {
	u8 unit;
	u8 slot;
	u8 sys_no;
	u16 myndno;
	u32 io_base;
	u32 io_size;
	u16 xoff;
	u16 cpusts_off;
	u16 bufcnt_off;
	u16 lwin_off;
	u16 lwinsiz;
	u16 wwin_off;
	u16 wwinsiz;
	u16 ldevsiz;
	u16 wdevsiz;
	struct f3rp70_m3flnet_myinf myinf;
	u32 rfrs_time_us;
};

/*
 * Lock hierarchy (strictly unidirectional, no sleeping across status_lock,
 * never hold any lock across copy_from_user/copy_to_user or thread sleeps):
 *   op_lock -> status_lock (leaf snapshot for GET_* / /proc/m3flnet)
 *   op_lock -> Level 2 f3rp70-m3dev APIs
 *   op_lock -> Level 1 f3rp70-bus APIs
 */
struct f3rp70_m3flnet {
	struct f3rp70_bus *bus;
	struct f3rp70_m3dev *m3dev;

	struct mutex op_lock;		/* serializes module/BUFCNT/DMA ops */
	struct mutex status_lock;	/* leaf lock for status/proc snapshot */

	struct miscdevice misc;
	struct proc_dir_entry *proc_entry;
	struct task_struct *thread;
	wait_queue_head_t start_wq;

	bool started;
	bool ms_mode;
	int ticks;
	unsigned int active_table;

	unsigned int modnum;
	u16 sys_no_inf[F3RP70_M3FLNET_SYS_SLOTS];
	struct f3rp70_m3flnet_mod_state mods[F3RP70_M3FLNET_MAX_MODULES];
	struct f3rp70_m3flnet_mysts cpusts;
	u16 refnode[F3RP70_M3FLNET_MAX_MODULES][F3RP70_M3FLNET_NODE_WORDS];
	struct f3rp70_m3flnet_flmbuf link_sts[F3RP70_M3FLNET_MAX_MODULES];
	struct f3rp70_m3flnet_stninf
		stninf[F3RP70_M3FLNET_MAX_MODULES][F3RP70_M3FLNET_MAX_NODES];

	/* Bounce buffers owned exclusively under op_lock by refresh / io. */
	u16 l_bounce[F3RP70_M3FLNET_COM1_MAX_WORDS];
	u16 w_bounce[F3RP70_M3FLNET_COM2_MAX_WORDS];
};

extern const struct file_operations __f3rp70_m3flnet_chrdev_fops;
extern const struct proc_ops __f3rp70_m3flnet_proc_ops;

/* FLC DPRAM helpers delegated to Level 1 f3rp70-bus (f3rp70_m3flnet_io.c). */
int __f3rp70_m3flnet_io_flc_read(struct f3rp70_m3flnet *flnet,
				 unsigned int offset, u16 *dst,
				 unsigned int words);
int __f3rp70_m3flnet_io_flc_write(struct f3rp70_m3flnet *flnet,
				  unsigned int offset, const u16 *src,
				  unsigned int words);
int __f3rp70_m3flnet_io_flc_zero(struct f3rp70_m3flnet *flnet);

/* Hardware / module helpers; caller holds flnet->op_lock unless noted. */
int __f3rp70_m3flnet_io_m3dev_get_link_config_locked(struct f3rp70_m3flnet *flnet,
						     u16 relay_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT],
						     u16 reg_cnt[F3RP70_M3DEV_LINK_SYSTEM_COUNT]);
int __f3rp70_m3flnet_io_m3dev_rw_link_locked(struct f3rp70_m3flnet *flnet,
					     bool is_reg, bool is_write,
					     s32 no, s32 num, u16 *buf);
/* Caller holds flnet->op_lock or flnet->status_lock. */
int __f3rp70_m3flnet_io_find_sys_locked(const struct f3rp70_m3flnet *flnet,
					s32 sys_no);
int __f3rp70_m3flnet_io_check_link_locked(struct f3rp70_m3flnet *flnet,
					  const struct f3rp70_m3flnet_mod_state *mod);
int __f3rp70_m3flnet_io_set_sys_no_locked(struct f3rp70_m3flnet *flnet,
					  s32 flag,
					  const u16 sys_no_pos[F3RP70_M3FLNET_SYS_SLOTS]);
int __f3rp70_m3flnet_io_write_refnode_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     const u16 words[F3RP70_M3FLNET_NODE_WORDS]);
int __f3rp70_m3flnet_io_write_cpu_status_locked(struct f3rp70_m3flnet *flnet);
int __f3rp70_m3flnet_io_write_com_status_locked(struct f3rp70_m3flnet *flnet,
						unsigned int table_no,
						const struct f3rp70_m3flnet_mysts *src);
int __f3rp70_m3flnet_io_read_next_node_locked(struct f3rp70_m3flnet *flnet,
					      const struct f3rp70_m3flnet_mod_state *mod,
					      u16 *next_node);
int __f3rp70_m3flnet_io_sprdend_on_locked(struct f3rp70_m3flnet *flnet,
					  const struct f3rp70_m3flnet_mod_state *mod);
int __f3rp70_m3flnet_io_read_stninf_locked(struct f3rp70_m3flnet *flnet,
					   unsigned int table_no, u16 node,
					   struct f3rp70_m3flnet_stninf *out);
void __f3rp70_m3flnet_io_cache_stninf_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no, u16 node,
					     const struct f3rp70_m3flnet_stninf *stn);
int __f3rp70_m3flnet_io_read_sts_locked(struct f3rp70_m3flnet *flnet,
					unsigned int table_no,
					struct f3rp70_m3flnet_flmbuf *out);
int __f3rp70_m3flnet_io_read_com1_locked(struct f3rp70_m3flnet *flnet,
					 unsigned int table_no, u16 l_address,
					 u16 l_size);
int __f3rp70_m3flnet_io_read_com2_locked(struct f3rp70_m3flnet *flnet,
					 unsigned int table_no, u16 w_address,
					 u16 w_size);
int __f3rp70_m3flnet_io_refresh_myinf_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     struct f3rp70_m3flnet_myinf *out,
					     bool *changed);
int __f3rp70_m3flnet_io_write_flcom12_locked(struct f3rp70_m3flnet *flnet,
					     unsigned int table_no,
					     u32 reln, unsigned int rel_flc_off,
					     u32 regn, unsigned int reg_flc_off,
					     bool defer_on_change);

/* Refresh worker (f3rp70_m3flnet_refresh.c). */
int __f3rp70_m3flnet_refresh_clamp_period(int period, bool ms_mode);
void __f3rp70_m3flnet_refresh_cycle(struct f3rp70_m3flnet *flnet);
int __f3rp70_m3flnet_refresh_thread(void *data);

#endif
