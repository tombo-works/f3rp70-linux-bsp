/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3WDT_UAPI_H
#define F3RP70_M3WDT_UAPI_H

#include <linux/ioctl.h>

/* 4.14-compatible /dev/m3wdt ioctl ABI. Do not change layout or numbers. */
#define F3RP70_M3WDT_MAGIC	'W'
#define M3WDT_MAGIC		F3RP70_M3WDT_MAGIC

#define M3WDT_SETTIMEOUT	_IOW(F3RP70_M3WDT_MAGIC, 0, int)
#define M3WDT_KEEPALIVE		_IOW(F3RP70_M3WDT_MAGIC, 1, int)
#define M3WDT_START		_IOW(F3RP70_M3WDT_MAGIC, 2, int)
#define M3WDT_STOP		_IOW(F3RP70_M3WDT_MAGIC, 3, int)
#define M3WDT_SETMODE		_IOW(F3RP70_M3WDT_MAGIC, 4, int)
/* Legacy 4.14 encodes GETMODE with _IOW while performing copy_to_user(). */
#define M3WDT_GETMODE		_IOW(F3RP70_M3WDT_MAGIC, 5, int)

#define M3WDT_MODE_RESET	0x0000
#define M3WDT_MODE_HALT		0x0001
#define M3WDT_MODE_SIG		0x0002
#define M3WDT_MODE_CLOSESTOP	0x8000

#endif
