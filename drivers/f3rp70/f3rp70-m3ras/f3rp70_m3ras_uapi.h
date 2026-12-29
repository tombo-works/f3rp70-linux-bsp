/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3RAS_UAPI_H
#define F3RP70_M3RAS_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* 4.14-compatible /dev/m3ras ioctl ABI. Do not change layout or numbers. */
#define F3RP70_M3RAS_MAGIC	'P'

struct m3ras_lr_status {
	__u16 wire_change;
	__u16 wire_disconnect;
	__u16 wire_ng_position[8];
};

struct m3ras_cpu_status {
	__s32 do_output;
	__s32 cpu_status;
};

struct m3ras_notify_fail {
	__s32 mode;
	__s32 qid;
};

#define M3RAS_LR_CHK		_IOR(F3RP70_M3RAS_MAGIC, 1, struct m3ras_lr_status)
#define M3RAS_CPU_CHK		_IOR(F3RP70_M3RAS_MAGIC, 2, struct m3ras_cpu_status)
#define M3RAS_RESET		_IO(F3RP70_M3RAS_MAGIC, 11)
#define M3RAS_FAIL_OUTPUT	_IOW(F3RP70_M3RAS_MAGIC, 12, int)
#define M3RAS_NOTIFY_FAIL	_IOW(F3RP70_M3RAS_MAGIC, 21, struct m3ras_notify_fail)
#define M3RAS_NOTIFY_HEAT	_IOW(F3RP70_M3RAS_MAGIC, 22, int)

/*
 * Legacy 4.14 m3ras.h positive error codes (negated when returned by ioctl):
 *   449: S_m3ras_LRCHK_ERROR, 450: S_m3ras_CPUCHK_ERROR,
 *   459: S_m3ras_BUS_ERROR,   460: S_m3ras_INTERNAL_ERROR
 */
#define F3RP70_M3RAS_ERR_BASE		448
#define F3RP70_M3RAS_ERR_LRCHK		(F3RP70_M3RAS_ERR_BASE + 1)  /* 449 */
#define F3RP70_M3RAS_ERR_CPUCHK		(F3RP70_M3RAS_ERR_BASE + 2)  /* 450 */
#define F3RP70_M3RAS_ERR_BUS		(F3RP70_M3RAS_ERR_BASE + 11) /* 459 */
#define F3RP70_M3RAS_ERR_INTERNAL	(F3RP70_M3RAS_ERR_BASE + 12) /* 460 */

/* Legacy 4.14 m3ras.h C source compatibility aliases. */
#define M3RAS_FAIL_DETECT		M3RAS_NOTIFY_FAIL
#define M3RAS_HEAT_ALARM		M3RAS_NOTIFY_HEAT

/* Legacy 4.14 SysV message types delivered by /dev/m3ras notifications. */
#define F3RP70_M3RAS_FAIL_TYPE		4L
#define F3RP70_M3RAS_HEAT_TYPE		5L

#endif
