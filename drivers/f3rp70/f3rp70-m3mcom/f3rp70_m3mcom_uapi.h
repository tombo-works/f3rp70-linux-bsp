/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3MCOM_UAPI_H
#define F3RP70_M3MCOM_UAPI_H

#include <linux/ioctl.h>

/* 4.14-compatible /dev/m3mcom ioctl ABI (drivers/f3rp7x/m3mcom.h). */
#define F3RP70_M3MCOM_MAGIC		'C'
#define M3MCOM_SERVER_START		_IOW(F3RP70_M3MCOM_MAGIC, 3, int)
#define M3MCOM_SERVER_MS_START		_IOW(F3RP70_M3MCOM_MAGIC, 4, int)

/*
 * 4.14-compatible custom error codes (M_m3mcom = 156; returned negated):
 *   177: S_m3mcom_INVALID_FUNC
 */
#define F3RP70_M3MCOM_ERR_BASE		156
#define F3RP70_M3MCOM_ERR_INVALID_FUNC	(F3RP70_M3MCOM_ERR_BASE + 21)

/* Legacy compatibility alias. */
#define M3MCOM_ERR_INVALID_FUNC		F3RP70_M3MCOM_ERR_INVALID_FUNC

#endif
