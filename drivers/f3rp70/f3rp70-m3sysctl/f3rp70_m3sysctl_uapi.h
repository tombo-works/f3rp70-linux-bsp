/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

/* f3rp70_m3sysctl_uapi.h - F3RP70 System Control Driver API */

#ifndef F3RP70_M3SYSCTL_UAPI_H
#define F3RP70_M3SYSCTL_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

/*
 * ARM32 target UAPI: ioctl payloads keep legacy 4.14 native unsigned long and
 * unsigned char * argument types for cast-free C source compatibility.
 */
#define F3RP70_M3SYSCTL_MAGIC	'S'
#define M3SC_MAGIC		F3RP70_M3SYSCTL_MAGIC

#define M3SC_SET_LED         _IOW(M3SC_MAGIC,  1, unsigned long)
#define M3SC_GET_LED         _IOR(M3SC_MAGIC,  2, unsigned long)

#define M3SC_SET_US_LED      _IOW(M3SC_MAGIC, 11, unsigned long)
#define M3SC_GET_US_LED      _IOR(M3SC_MAGIC, 12, unsigned long)
#define M3SC_SET_OS_LED      _IOW(M3SC_MAGIC, 13, unsigned long)
#define M3SC_SET_SD1_LED     _IOW(M3SC_MAGIC, 14, unsigned long)

/* Extensions use unsigned long 0/1 values; LED GET reads output register state. */
#define M3SC_GET_OS_LED      _IOR(M3SC_MAGIC, 15, unsigned long)
#define M3SC_SET_SD2_LED     _IOW(M3SC_MAGIC, 16, unsigned long)
#define M3SC_GET_SD1_LED     _IOR(M3SC_MAGIC, 17, unsigned long)
#define M3SC_GET_SD2_LED     _IOR(M3SC_MAGIC, 18, unsigned long)

#define M3SC_GET_SW          _IOR(M3SC_MAGIC, 21, unsigned long)

#define M3SC_CHECK_BAT       _IOR(M3SC_MAGIC, 31, unsigned long)
#define M3SC_SHOW_REG        _IOR(M3SC_MAGIC, 32, unsigned long)

#define M3SC_LOG_ADD         _IOW(M3SC_MAGIC, 41, unsigned char *)
#define M3SC_LOG_CLR         _IO(M3SC_MAGIC,  42)
#define M3SC_LOG_MSG_SIZE    128U

/* LED parameters */
#define LED_RUN_FLG          (1 << 0)
#define LED_ALM_FLG          (1 << 1)
#define LED_ERR_FLG          (1 << 2)

#define LED_US1_FLG          (1 << 0)
#define LED_US2_FLG          (1 << 1)
#define LED_US3_FLG          (1 << 2)

/*
 * M3SC_SET_LED / M3SC_SET_US_LED bitfield layout (4.14 m3sysctl.h):
 *   upper byte [10:8]: select mask (1 = update this LED)
 *   lower byte  [2:0]: target state (1 = ON, 0 = OFF)
 * Thus M3SC_LED_*_OFF sets only the select bit, and M3SC_LED_*_ON sets both.
 */
#define M3SC_LED_RUN_OFF     (LED_RUN_FLG << 8)
#define M3SC_LED_ALM_OFF     (LED_ALM_FLG << 8)
#define M3SC_LED_ERR_OFF     (LED_ERR_FLG << 8)
#define M3SC_LED_US1_OFF     (LED_US1_FLG << 8)
#define M3SC_LED_US2_OFF     (LED_US2_FLG << 8)
#define M3SC_LED_US3_OFF     (LED_US3_FLG << 8)

#define M3SC_LED_RUN_ON      (M3SC_LED_RUN_OFF | LED_RUN_FLG)
#define M3SC_LED_ALM_ON      (M3SC_LED_ALM_OFF | LED_ALM_FLG)
#define M3SC_LED_ERR_ON      (M3SC_LED_ERR_OFF | LED_ERR_FLG)
#define M3SC_LED_US1_ON      (M3SC_LED_US1_OFF | LED_US1_FLG)
#define M3SC_LED_US2_ON      (M3SC_LED_US2_OFF | LED_US2_FLG)
#define M3SC_LED_US3_ON      (M3SC_LED_US3_OFF | LED_US3_FLG)

#endif /* F3RP70_M3SYSCTL_UAPI_H */
