/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3CPU_UAPI_H
#define F3RP70_M3CPU_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* 4.14-compatible /dev/m3cpu ioctl ABI. Do not change layout or numbers. */
struct m3cpu_notify_irq {
	__u16 unit;
	__u16 slot;
	union {
		__u32 channel;
		__u16 mask[4];
	} data;
	__s32 qid;
};

struct m3cpu_notify_signal {
	__s32 slot;
	char name[8];
	__u16 data;
};

/*
 * ARM32-native ABI matching 4.14 m3cpu.h: pdata is a direct user pointer so
 * legacy ARM32 C callers pass u16 buffers without casts.
 */
struct m3cpu_access_com {
	__u16 cpuno;
	__u16 start;
	__u16 count;
	__u16 *pdata;
};

#define M3CPU_MCMD_MAX_DATA		(1024 - 4)

/*
 * 4.14 packed layout uses 2-byte alignment throughout (timeout/com_id are
 * stored as 4-byte little-endian arrays so sizeof(struct m3cpu_cmd) == 2082
 * without trailing padding or packed-attribute warnings).
 */
struct m3cpu_cmd_request {
	__u8 format_code;
	__u8 response_option;
	__u8 com_id[4];
	__u8 src_net_addr;
	__u8 src_node_addr;
	__u8 src_slot;
	__u8 src_unit;
	__u8 dest_net_addr;
	__u8 dest_node_addr;
	__u8 dest_slot;
	__u8 dest_unit;
	__u8 main_code;
	__u8 sub_code;
	__u16 data_size;
	union {
		__u8 b_data[M3CPU_MCMD_MAX_DATA];
		__u16 w_data[M3CPU_MCMD_MAX_DATA / 2];
	} data_buff;
};

struct m3cpu_cmd_response {
	__u8 format_code;
	__u8 response_option;
	__u8 com_id[4];
	__u8 src_net_addr;
	__u8 src_node_addr;
	__u8 src_slot;
	__u8 src_unit;
	__u8 dest_net_addr;
	__u8 dest_node_addr;
	__u8 dest_slot;
	__u8 dest_unit;
	__u8 main_code;
	__u8 sub_code;
	__u16 data_size;
	__u16 error_code;
	union {
		__u8 b_data[M3CPU_MCMD_MAX_DATA];
		__u16 w_data[M3CPU_MCMD_MAX_DATA / 2];
	} data_buff;
};

struct m3cpu_cmd {
	__u8 timeout[4];
	struct m3cpu_cmd_request request;
	struct m3cpu_cmd_response response;
};

#define F3RP70_M3CPU_MAGIC		'C'

#define M3CPU_ACCS_CMD			_IOW(F3RP70_M3CPU_MAGIC, 1, struct m3cpu_cmd)
#define M3CPU_ACCS_CMD_BIG		_IOW(F3RP70_M3CPU_MAGIC, 2, struct m3cpu_cmd)
#define M3CPU_NOTIFY_GET_NUM		_IOR(F3RP70_M3CPU_MAGIC, 11, int)
#define M3CPU_NOTIFY_GET_TYPE		_IOR(F3RP70_M3CPU_MAGIC, 12, int)
#define M3CPU_READ_COM			_IOR(F3RP70_M3CPU_MAGIC, 21, struct m3cpu_access_com)
#define M3CPU_WRITE_COM			_IOW(F3RP70_M3CPU_MAGIC, 22, struct m3cpu_access_com)
#define M3CPU_NOTIFY_SEND		_IOW(F3RP70_M3CPU_MAGIC, 31, struct m3cpu_notify_signal)
#define M3CPU_NOTIFY_ENABLE		_IOW(F3RP70_M3CPU_MAGIC, 41, struct m3cpu_notify_irq)
#define M3CPU_NOTIFY_DISABLE		_IOW(F3RP70_M3CPU_MAGIC, 42, struct m3cpu_notify_irq)

/*
 * Legacy 4.14 m3cpu.h positive error codes (negated when returned by ioctl):
 *   157: S_m3cpu_MODULE_NOT_FOUND, 159: S_m3cpu_INVALID_SLOT,
 *   160: S_m3cpu_INVALID_NUMBER,   161: S_m3cpu_INVALID_FUNC,
 *   162: S_m3cpu_INVALID_MODULE,   163: S_m3cpu_TIMEOUT_ERROR,
 *   166: S_m3cpu_INTERNAL_ERROR
 */
#define F3RP70_M3CPU_ERR_BASE			156
#define F3RP70_M3CPU_ERR_MODULE_NOT_FOUND	(F3RP70_M3CPU_ERR_BASE + 1)  /* 157 */
#define F3RP70_M3CPU_ERR_INVALID_SLOT		(F3RP70_M3CPU_ERR_BASE + 3)  /* 159 */
#define F3RP70_M3CPU_ERR_INVALID_NUMBER		(F3RP70_M3CPU_ERR_BASE + 4)  /* 160 */
#define F3RP70_M3CPU_ERR_INVALID_FUNC		(F3RP70_M3CPU_ERR_BASE + 5)  /* 161 */
#define F3RP70_M3CPU_ERR_INVALID_MODULE		(F3RP70_M3CPU_ERR_BASE + 6)  /* 162 */
#define F3RP70_M3CPU_ERR_TIMEOUT		(F3RP70_M3CPU_ERR_BASE + 7)  /* 163 */
#define F3RP70_M3CPU_ERR_INTERNAL		(F3RP70_M3CPU_ERR_BASE + 10) /* 166 */

/* Legacy compatibility aliases matching 4.14 m3cpu.h and prior 6.12 callers. */
#define M3CPU_GET_NUM			M3CPU_NOTIFY_GET_NUM
#define M3CPU_GET_TYPE			M3CPU_NOTIFY_GET_TYPE
#define M3CPU_SEND_SIG_EVENT		M3CPU_NOTIFY_SEND
#define M3CPU_ENABLE_INTER		M3CPU_NOTIFY_ENABLE
#define M3CPU_DISABLE_INTER		M3CPU_NOTIFY_DISABLE

#define M3CPU_NOTIFY_MODULE_NOT_FOUND	F3RP70_M3CPU_ERR_MODULE_NOT_FOUND
#define M3CPU_NOTIFY_INVALID_SLOT	F3RP70_M3CPU_ERR_INVALID_SLOT
#define M3CPU_NOTIFY_INVALID_NUMBER	F3RP70_M3CPU_ERR_INVALID_NUMBER
#define M3CPU_NOTIFY_INVALID_FUNC	F3RP70_M3CPU_ERR_INVALID_FUNC
#define M3CPU_NOTIFY_INVALID_MODULE	F3RP70_M3CPU_ERR_INVALID_MODULE
#define M3CPU_NOTIFY_TIMEOUT_ERROR	F3RP70_M3CPU_ERR_TIMEOUT
#define M3CPU_NOTIFY_INTERNAL_ERROR	F3RP70_M3CPU_ERR_INTERNAL

#endif
