/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3CPU_MCMD_H
#define F3RP70_M3CPU_MCMD_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
#include <stddef.h>

#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

#include "f3rp70_m3cpu_uapi.h"

#define F3RP70_M3CPU_MCMD_FORMAT_CODE	0xf1U
#define F3RP70_M3CPU_MCMD_CCA_BYTES	1024U
#define F3RP70_M3CPU_MCMD_REQ_HDR_BYTES	18U
#define F3RP70_M3CPU_MCMD_RES_HDR_BYTES	20U
#define F3RP70_M3CPU_MCMD_RES_MIN_SIZE	2U

int f3rp70_m3cpu_mcmd_validate_req(const struct m3cpu_cmd_request *req,
				   bool little_endian);
int f3rp70_m3cpu_mcmd_encode_req(const struct m3cpu_cmd_request *req,
				 unsigned int self_slot, bool little_endian,
				 u8 wire[F3RP70_M3CPU_MCMD_CCA_BYTES],
				 size_t *wire_len);
size_t f3rp70_m3cpu_mcmd_res_wire_len(u16 raw_data_size, bool little_endian);
int f3rp70_m3cpu_mcmd_decode_res(const u8 *wire, size_t wire_len,
				 const struct m3cpu_cmd_request *req,
				 bool little_endian,
				 struct m3cpu_cmd_response *res);
bool f3rp70_m3cpu_mcmd_res_matches_req(const struct m3cpu_cmd_request *req,
				       const struct m3cpu_cmd_response *res);

#endif
