/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3MCOM_DEV_H
#define F3RP70_M3MCOM_DEV_H

#include "f3rp70_m3mcom_cmd.h"

/*
 * Pure-logic handlers for M-command PLC device access commands:
 *   - 26-01 / 26-02: contiguous read / write (BIT / WORD / LONG)
 *   - 26-03 / 26-04: random read / write
 *   - 26-05:         fill write
 *   - 26-09 / 26-0a: large word read / write
 *   - 31-01:         forced set/reset (BIT)
 *
 * Covers internal (I/D), shared (E/R), DIO (X/Y with bit shift and
 * 4.14-compatible out-of-range read zero-fill), and special relays (M197..200).
 */
u16 f3rp70_m3mcom_dev_handle(const struct f3rp70_m3mcom_ops *ops, void *ctx,
			     struct f3rp70_m3mcom_cmd_work *work,
			     u8 sub, const u8 *rq, u16 rq_size,
			     u8 *rp, u16 *res_size);

u16 f3rp70_m3mcom_dev_handle_setadd(const struct f3rp70_m3mcom_ops *ops,
				    void *ctx,
				    struct f3rp70_m3mcom_cmd_work *work,
				    const u8 *rq, u16 rq_size);

#endif
