/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3FLNET_UAPI_H
#define F3RP70_M3FLNET_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

#define F3RP70_M3FLNET_MAGIC		'f'
#define F3RP70_M3FLNET_IOC_MAGIC	F3RP70_M3FLNET_MAGIC

/*
 * 4.14-compatible custom error codes (M_m3flnet = 384; returned negated):
 *   414: S_m3flnet_INVALID_NUMBER      415: S_m3flnet_DEVICE_MISMATCH
 *   416: S_m3flnet_DEVICE_NUMBER_OVER  417: S_m3flnet_DEVICE_ENTRY_ERROR
 *   418: S_m3flnet_NODATA              419: S_m3flnet_DMA_ERROR
 *   420: S_m3flnet_IOBUS_ERROR         421: S_m3flnet_ASSIGN_ERROR
 *   422: S_m3flnet_INTERNAL_ERROR      423: S_m3flnet_NOLINK
 *   424: S_m3Lib_INVALID_FUNC
 */
#define F3RP70_M3FLNET_ERR_BASE			384
#define F3RP70_M3FLNET_ERR_INVALID_NUMBER	(F3RP70_M3FLNET_ERR_BASE + 30)
#define F3RP70_M3FLNET_ERR_DEVICE_MISMATCH	(F3RP70_M3FLNET_ERR_BASE + 31)
#define F3RP70_M3FLNET_ERR_DEVICE_NUMBER_OVER	(F3RP70_M3FLNET_ERR_BASE + 32)
#define F3RP70_M3FLNET_ERR_DEVICE_ENTRY_ERROR	(F3RP70_M3FLNET_ERR_BASE + 33)
#define F3RP70_M3FLNET_ERR_NODATA		(F3RP70_M3FLNET_ERR_BASE + 34)
#define F3RP70_M3FLNET_ERR_DMA_ERROR		(F3RP70_M3FLNET_ERR_BASE + 35)
#define F3RP70_M3FLNET_ERR_IOBUS_ERROR		(F3RP70_M3FLNET_ERR_BASE + 36)
#define F3RP70_M3FLNET_ERR_ASSIGN_ERROR		(F3RP70_M3FLNET_ERR_BASE + 37)
#define F3RP70_M3FLNET_ERR_INTERNAL_ERROR	(F3RP70_M3FLNET_ERR_BASE + 38)
#define F3RP70_M3FLNET_ERR_NOLINK		(F3RP70_M3FLNET_ERR_BASE + 39)
#define F3RP70_M3FLNET_ERR_INVALID_FUNC		(F3RP70_M3FLNET_ERR_BASE + 40)

#define F3RP70_M3FLNET_SYS_SLOTS		8U
#define F3RP70_M3FLNET_NODE_WORDS		16U
#define F3RP70_M3FLNET_COM1_MAX_WORDS		512U
#define F3RP70_M3FLNET_COM2_MAX_WORDS		8192U

struct f3rp70_m3flnet_mysts {
	__u16 almerr;
	__u16 runstp;
	__u16 errcode;
	__u16 ref;
};

struct f3rp70_m3flnet_flmbuf {
	__u16 online[F3RP70_M3FLNET_NODE_WORDS];
	__u16 rdy[F3RP70_M3FLNET_NODE_WORDS];
	__u16 run[F3RP70_M3FLNET_NODE_WORDS];
	__u16 refresh[F3RP70_M3FLNET_NODE_WORDS];
};

struct f3rp70_m3flnet_set_sys_no {
	__s32 flag;
	__u16 sys_no_pos[F3RP70_M3FLNET_SYS_SLOTS];
};

struct f3rp70_m3flnet_node_bitmap {
	__s32 sys_no;
	__u16 words[F3RP70_M3FLNET_NODE_WORDS];
};

/*
 * User pointer fields use fixed-width __u32 to match the 32-bit ARM
 * libm3.so.1.0.2 binary ABI identically on both 32-bit ARM and 64-bit hosts.
 */
struct f3rp70_m3flnet_read_com {
	__s32 sys_no;
	__u8 node;
	__u8 pad[3];
	__u32 num;
	__u32 data_ptr;
};

struct f3rp70_m3flnet_com_status {
	__s32 sys_no;
	__u32 data_ptr;
};

struct f3rp70_m3flnet_write_com {
	__s32 sys_no;
	__u32 reln;
	__u32 rel_ptr;
	__u32 regn;
	__u32 reg_ptr;
};

struct f3rp70_m3flnet_write_node_com {
	__s32 sys_no;
	__u32 num;
	__u32 data_ptr;
};

#define F3RP70_M3FLNET_SET_SYS_NO \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x40, struct f3rp70_m3flnet_set_sys_no)
#define F3RP70_M3FLNET_SET_NODE \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x41, struct f3rp70_m3flnet_node_bitmap)
#define F3RP70_M3FLNET_GET_NODE \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x42, struct f3rp70_m3flnet_node_bitmap)
#define F3RP70_M3FLNET_SET_OP \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x43, __u16)
#define F3RP70_M3FLNET_GET_OP \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x44, struct f3rp70_m3flnet_node_bitmap)
#define F3RP70_M3FLNET_SET_ER \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x45, __u16)
#define F3RP70_M3FLNET_GET_ER \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x46, struct f3rp70_m3flnet_node_bitmap)
#define F3RP70_M3FLNET_SET_ST \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x47, __u16)
#define F3RP70_M3FLNET_GET_NT \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x48, struct f3rp70_m3flnet_node_bitmap)
#define F3RP70_M3FLNET_LINK_REFRESH_START \
	_IOWR(F3RP70_M3FLNET_MAGIC, 0x49, __s32)
#define F3RP70_M3FLNET_READ_COM1 \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x4a, struct f3rp70_m3flnet_read_com)
#define F3RP70_M3FLNET_READ_COM2 \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x4b, struct f3rp70_m3flnet_read_com)
#define F3RP70_M3FLNET_READ_COM_STATUS \
	_IOR(F3RP70_M3FLNET_MAGIC, 0x4c, struct f3rp70_m3flnet_com_status)
#define F3RP70_M3FLNET_WRITE_COM \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x4d, struct f3rp70_m3flnet_write_com)
#define F3RP70_M3FLNET_WRITE_COM_STATUS \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x4e, struct f3rp70_m3flnet_com_status)
/*
 * Legacy 4.14 m3flnet.h skips command number 0x4f and encodes
 * NODE_READ_COM1/2 with _IOW despite reading into the user pointer.
 */
#define F3RP70_M3FLNET_NODE_READ_COM1 \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x50, struct f3rp70_m3flnet_read_com)
#define F3RP70_M3FLNET_NODE_READ_COM2 \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x51, struct f3rp70_m3flnet_read_com)
#define F3RP70_M3FLNET_NODE_WRITE_COM1 \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x52, struct f3rp70_m3flnet_write_node_com)
#define F3RP70_M3FLNET_NODE_WRITE_COM2 \
	_IOW(F3RP70_M3FLNET_MAGIC, 0x53, struct f3rp70_m3flnet_write_node_com)
#define F3RP70_M3FLNET_LINK_REFRESH_MS_START \
	_IOWR(F3RP70_M3FLNET_MAGIC, 0x54, __s32)

/* 4.14 m3flnet.h C-source compatibility aliases. */
#define FLNT_MAGIC			F3RP70_M3FLNET_MAGIC
#define FLNT_SET_SYS_NO			F3RP70_M3FLNET_SET_SYS_NO
#define FLNT_SET_NODE			F3RP70_M3FLNET_SET_NODE
#define FLNT_GET_NODE			F3RP70_M3FLNET_GET_NODE
#define FLNT_SET_OP			F3RP70_M3FLNET_SET_OP
#define FLNT_GET_OP			F3RP70_M3FLNET_GET_OP
#define FLNT_SET_ER			F3RP70_M3FLNET_SET_ER
#define FLNT_GET_ER			F3RP70_M3FLNET_GET_ER
#define FLNT_SET_ST			F3RP70_M3FLNET_SET_ST
#define FLNT_GET_NT			F3RP70_M3FLNET_GET_NT
#define FLNT_LINK_REFRESH_START		F3RP70_M3FLNET_LINK_REFRESH_START
#define FLNT_READ_COM1			F3RP70_M3FLNET_READ_COM1
#define FLNT_READ_COM2			F3RP70_M3FLNET_READ_COM2
#define FLNT_READ_COM_STATUS		F3RP70_M3FLNET_READ_COM_STATUS
#define FLNT_WRITE_COM			F3RP70_M3FLNET_WRITE_COM
#define FLNT_WRITE_COM_STATUS		F3RP70_M3FLNET_WRITE_COM_STATUS
#define FLNT_NODE_READ_COM1		F3RP70_M3FLNET_NODE_READ_COM1
#define FLNT_NODE_READ_COM2		F3RP70_M3FLNET_NODE_READ_COM2
#define FLNT_NODE_WRITE_COM1		F3RP70_M3FLNET_NODE_WRITE_COM1
#define FLNT_NODE_WRITE_COM2		F3RP70_M3FLNET_NODE_WRITE_COM2
#define FLNT_LINK_REFRESH_MS_START	F3RP70_M3FLNET_LINK_REFRESH_MS_START

#endif
