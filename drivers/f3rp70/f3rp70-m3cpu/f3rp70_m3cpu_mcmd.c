// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/build_bug.h>
#include <linux/errno.h>
#include <linux/stddef.h>
#include <linux/string.h>
#else
#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>
#endif

#include "f3rp70_m3cpu_mcmd.h"
#include "f3rp70_m3cpu_signal.h"

/*
 * Legacy 4.14 little-endian M3CPU_ACCS_CMD performs 32-bit WORDSWAP only on
 * these 5 device-access opcodes because sequence CPUs store 32-bit device
 * numbers and LONG register values in big-endian word order across the 16-bit
 * shared bus.
 */
#define F3RP70_M3CPU_MCMD_DEV_READ		0x2601U
#define F3RP70_M3CPU_MCMD_DEV_WRITE		0x2602U
#define F3RP70_M3CPU_MCMD_DEV_RREAD		0x2603U
#define F3RP70_M3CPU_MCMD_DEV_RWRITE		0x2604U
#define F3RP70_M3CPU_MCMD_SETDEV_WRITE		0x2701U

#define F3RP70_M3CPU_MCMD_ACC_WORD		2U
#define F3RP70_M3CPU_MCMD_ACC_LONG		4U

#define F3RP70_M3CPU_MCMD_DEV_MAX_LONG		128U
#define F3RP70_M3CPU_MCMD_RREAD_MAX		128U
#define F3RP70_M3CPU_MCMD_RWRITE_MAX		64U
#define F3RP70_M3CPU_MCMD_SETDEV_MAX		32U

#define F3RP70_M3CPU_MCMD_OFF_FORMAT		0U
#define F3RP70_M3CPU_MCMD_OFF_SRC_NET		6U
#define F3RP70_M3CPU_MCMD_OFF_SRC_SLOT		8U
#define F3RP70_M3CPU_MCMD_OFF_DEST_NET		10U
#define F3RP70_M3CPU_MCMD_OFF_DEST_SLOT		12U
/*
 * Host UAPI struct order at byte 14..15 is (main_code, sub_code). On the
 * little-endian 16-bit CCA wire each header byte pair is swapped, placing
 * sub_code at wire byte 14 and main_code at wire byte 15.
 */
#define F3RP70_M3CPU_MCMD_OFF_OPCODE_PAIR	14U
#define F3RP70_M3CPU_MCMD_WIRE_OFF_SUB		14U
#define F3RP70_M3CPU_MCMD_WIRE_OFF_MAIN		15U
#define F3RP70_M3CPU_MCMD_OFF_REQ_DATA		18U
#define F3RP70_M3CPU_MCMD_OFF_RES_DATA		20U

static_assert(offsetof(struct m3cpu_cmd_request, format_code) ==
	      F3RP70_M3CPU_MCMD_OFF_FORMAT, "format_code offset");
static_assert(offsetof(struct m3cpu_cmd_request, src_net_addr) ==
	      F3RP70_M3CPU_MCMD_OFF_SRC_NET, "src_net_addr offset");
static_assert(offsetof(struct m3cpu_cmd_request, src_slot) ==
	      F3RP70_M3CPU_MCMD_OFF_SRC_SLOT, "src_slot offset");
static_assert(offsetof(struct m3cpu_cmd_request, dest_net_addr) ==
	      F3RP70_M3CPU_MCMD_OFF_DEST_NET, "dest_net_addr offset");
static_assert(offsetof(struct m3cpu_cmd_request, dest_slot) ==
	      F3RP70_M3CPU_MCMD_OFF_DEST_SLOT, "dest_slot offset");
static_assert(offsetof(struct m3cpu_cmd_request, main_code) ==
	      F3RP70_M3CPU_MCMD_OFF_OPCODE_PAIR, "main_code offset");
static_assert(offsetof(struct m3cpu_cmd_request, sub_code) ==
	      F3RP70_M3CPU_MCMD_OFF_OPCODE_PAIR + 1U, "sub_code offset");
static_assert(offsetof(struct m3cpu_cmd_request, data_buff) ==
	      F3RP70_M3CPU_MCMD_OFF_REQ_DATA, "req data_buff offset");
static_assert(offsetof(struct m3cpu_cmd_response, data_buff) ==
	      F3RP70_M3CPU_MCMD_OFF_RES_DATA, "res data_buff offset");

#define F3RP70_M3CPU_MCMD_SEQ_TOP_OFF		6U
#define F3RP70_M3CPU_MCMD_SEQ_WR_DATA_OFF	10U
#define F3RP70_M3CPU_MCMD_LIST_HDR_OFF		4U
#define F3RP70_M3CPU_MCMD_RREAD_STRIDE		6U
#define F3RP70_M3CPU_MCMD_RREAD_DEV_OFF		2U
#define F3RP70_M3CPU_MCMD_RWRITE_W_STRIDE	8U
#define F3RP70_M3CPU_MCMD_RWRITE_L_STRIDE	10U
#define F3RP70_M3CPU_MCMD_RWRITE_DEV_OFF	2U
#define F3RP70_M3CPU_MCMD_RWRITE_VAL_OFF	6U
#define F3RP70_M3CPU_MCMD_SETDEV_STRIDE		6U
#define F3RP70_M3CPU_MCMD_U32_BYTES		4U

static u16 f3rp70_m3cpu_mcmd_bswap16(u16 v)
{
	return (u16)((v >> 8) | (v << 8));
}

static u16 f3rp70_m3cpu_mcmd_get_u16_le(const u8 *buf, size_t off)
{
	return (u16)buf[off] | ((u16)buf[off + 1U] << 8);
}

static void f3rp70_m3cpu_mcmd_swap_pair(u8 *buf, size_t off)
{
	u8 tmp = buf[off];

	buf[off] = buf[off + 1U];
	buf[off + 1U] = tmp;
}

static void f3rp70_m3cpu_mcmd_wordswap_u32(u8 *buf, size_t off)
{
	u8 lo0 = buf[off];
	u8 lo1 = buf[off + 1U];

	buf[off] = buf[off + 2U];
	buf[off + 1U] = buf[off + 3U];
	buf[off + 2U] = lo0;
	buf[off + 3U] = lo1;
}

static void f3rp70_m3cpu_mcmd_swap_header_pairs(u8 *buf)
{
	/*
	 * Legacy little-endian CCA layout swaps adjacent header bytes within
	 * each 16-bit bus word while leaving com_id (2..5) and data_size
	 * (16..17) untouched.
	 */
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_FORMAT);
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_SRC_NET);
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_SRC_SLOT);
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_DEST_NET);
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_DEST_SLOT);
	f3rp70_m3cpu_mcmd_swap_pair(buf, F3RP70_M3CPU_MCMD_OFF_OPCODE_PAIR);
}

/*
 * Match 4.14 f3rp7x_cpu.c fixed-capacity WORDSWAP loops across the full
 * request payload array rather than gating on data_size; unused trailing
 * bytes are zeroed by encode_req() after payload swapping.
 */
static void f3rp70_m3cpu_mcmd_swap_req_payload(u8 *data, u16 opcode)
{
	u16 access_type = f3rp70_m3cpu_mcmd_get_u16_le(data, 0U);
	unsigned int i;

	switch (opcode) {
	case F3RP70_M3CPU_MCMD_DEV_READ:
		f3rp70_m3cpu_mcmd_wordswap_u32(data,
					       F3RP70_M3CPU_MCMD_SEQ_TOP_OFF);
		break;
	case F3RP70_M3CPU_MCMD_DEV_WRITE:
		f3rp70_m3cpu_mcmd_wordswap_u32(data,
					       F3RP70_M3CPU_MCMD_SEQ_TOP_OFF);
		if (access_type == F3RP70_M3CPU_MCMD_ACC_LONG) {
			for (i = 0; i < F3RP70_M3CPU_MCMD_DEV_MAX_LONG; i++)
				f3rp70_m3cpu_mcmd_wordswap_u32(data,
							       F3RP70_M3CPU_MCMD_SEQ_WR_DATA_OFF +
							       i * F3RP70_M3CPU_MCMD_U32_BYTES);
		}
		break;
	case F3RP70_M3CPU_MCMD_DEV_RREAD:
		for (i = 0; i < F3RP70_M3CPU_MCMD_RREAD_MAX; i++)
			f3rp70_m3cpu_mcmd_wordswap_u32(data,
						       F3RP70_M3CPU_MCMD_LIST_HDR_OFF +
						       i * F3RP70_M3CPU_MCMD_RREAD_STRIDE +
						       F3RP70_M3CPU_MCMD_RREAD_DEV_OFF);
		break;
	case F3RP70_M3CPU_MCMD_DEV_RWRITE:
		if (access_type == F3RP70_M3CPU_MCMD_ACC_WORD) {
			for (i = 0; i < F3RP70_M3CPU_MCMD_RWRITE_MAX; i++) {
				size_t off = F3RP70_M3CPU_MCMD_LIST_HDR_OFF +
					     i * F3RP70_M3CPU_MCMD_RWRITE_W_STRIDE +
					     F3RP70_M3CPU_MCMD_RWRITE_DEV_OFF;

				f3rp70_m3cpu_mcmd_wordswap_u32(data, off);
			}
		} else if (access_type == F3RP70_M3CPU_MCMD_ACC_LONG) {
			for (i = 0; i < F3RP70_M3CPU_MCMD_RWRITE_MAX; i++) {
				size_t base = F3RP70_M3CPU_MCMD_LIST_HDR_OFF +
					      i * F3RP70_M3CPU_MCMD_RWRITE_L_STRIDE;

				f3rp70_m3cpu_mcmd_wordswap_u32(data, base +
							       F3RP70_M3CPU_MCMD_RWRITE_DEV_OFF);
				f3rp70_m3cpu_mcmd_wordswap_u32(data, base +
							       F3RP70_M3CPU_MCMD_RWRITE_VAL_OFF);
			}
		}
		break;
	case F3RP70_M3CPU_MCMD_SETDEV_WRITE:
		for (i = 0; i < F3RP70_M3CPU_MCMD_SETDEV_MAX; i++)
			f3rp70_m3cpu_mcmd_wordswap_u32(data,
						       F3RP70_M3CPU_MCMD_LIST_HDR_OFF +
						       i * F3RP70_M3CPU_MCMD_SETDEV_STRIDE);
		break;
	default:
		break;
	}
}

int f3rp70_m3cpu_mcmd_validate_req(const struct m3cpu_cmd_request *req,
				   bool little_endian)
{
	u16 data_size;

	if (!req)
		return -EINVAL;
	if (req->dest_slot < 1U || req->dest_slot > F3RP70_M3CPU_SLOTS)
		return -F3RP70_M3CPU_ERR_INVALID_SLOT;
	data_size = little_endian ? req->data_size :
				    f3rp70_m3cpu_mcmd_bswap16(req->data_size);
	if (data_size > M3CPU_MCMD_MAX_DATA ||
	    req->format_code != F3RP70_M3CPU_MCMD_FORMAT_CODE)
		return -F3RP70_M3CPU_ERR_INVALID_NUMBER;
	return 0;
}

int f3rp70_m3cpu_mcmd_encode_req(const struct m3cpu_cmd_request *req,
				 unsigned int self_slot, bool little_endian,
				 u8 wire[F3RP70_M3CPU_MCMD_CCA_BYTES],
				 size_t *wire_len)
{
	u16 data_size, opcode;
	size_t len, i;
	int ret;

	if (!req || !wire || !wire_len ||
	    !self_slot || self_slot > F3RP70_M3CPU_SLOTS)
		return -EINVAL;
	ret = f3rp70_m3cpu_mcmd_validate_req(req, little_endian);
	if (ret)
		return ret;

	/* Transform in-place on the 1024-byte wire buffer to avoid large stack frames. */
	memcpy(wire, req, F3RP70_M3CPU_MCMD_CCA_BYTES);
	if ((u8)(wire[F3RP70_M3CPU_MCMD_OFF_SRC_SLOT] - 1U) >=
	    F3RP70_M3CPU_SLOTS)
		wire[F3RP70_M3CPU_MCMD_OFF_SRC_SLOT] = (u8)self_slot;

	if (little_endian) {
		data_size = req->data_size;
		opcode = ((u16)req->main_code << 8) | req->sub_code;
		f3rp70_m3cpu_mcmd_swap_header_pairs(wire);
		f3rp70_m3cpu_mcmd_swap_req_payload(wire +
						   F3RP70_M3CPU_MCMD_OFF_REQ_DATA,
						   opcode);
		len = F3RP70_M3CPU_MCMD_REQ_HDR_BYTES + (size_t)data_size;
		if (len > F3RP70_M3CPU_MCMD_CCA_BYTES)
			len = F3RP70_M3CPU_MCMD_CCA_BYTES;
	} else {
		data_size = f3rp70_m3cpu_mcmd_bswap16(req->data_size);
		len = F3RP70_M3CPU_MCMD_REQ_HDR_BYTES + (size_t)data_size;
		if (len > F3RP70_M3CPU_MCMD_CCA_BYTES)
			len = F3RP70_M3CPU_MCMD_CCA_BYTES;
		if (len & 1U)
			len++;
		for (i = 0; i < len; i += 2U)
			f3rp70_m3cpu_mcmd_swap_pair(wire, i);
	}

	if (len < F3RP70_M3CPU_MCMD_CCA_BYTES)
		memset(wire + len, 0, F3RP70_M3CPU_MCMD_CCA_BYTES - len);
	*wire_len = len;
	return 0;
}

size_t f3rp70_m3cpu_mcmd_res_wire_len(u16 raw_data_size, bool little_endian)
{
	size_t len;

	/*
	 * Legacy response data_size includes the 2-byte error_code field.
	 * Guard against malformed < 2 values so the 20-byte header is always read.
	 */
	if (raw_data_size < F3RP70_M3CPU_MCMD_RES_MIN_SIZE)
		len = F3RP70_M3CPU_MCMD_RES_HDR_BYTES;
	else
		len = F3RP70_M3CPU_MCMD_REQ_HDR_BYTES + (size_t)raw_data_size;

	if (len > F3RP70_M3CPU_MCMD_CCA_BYTES)
		len = F3RP70_M3CPU_MCMD_CCA_BYTES;
	if (!little_endian && (len & 1U))
		len++;
	return len;
}

int f3rp70_m3cpu_mcmd_decode_res(const u8 *wire, size_t wire_len,
				 const struct m3cpu_cmd_request *req,
				 bool little_endian,
				 struct m3cpu_cmd_response *res)
{
	u8 *dst = (u8 *)res;
	u16 req_access, opcode;
	size_t i, data_bytes, words32;

	if (!wire || !req || !res ||
	    wire_len < F3RP70_M3CPU_MCMD_RES_HDR_BYTES ||
	    wire_len > F3RP70_M3CPU_MCMD_CCA_BYTES)
		return -EINVAL;
	if (!little_endian && (wire_len & 1U))
		return -EINVAL;

	memset(dst, 0, sizeof(*res));
	if (little_endian) {
		memcpy(dst, wire, wire_len);
		req_access = f3rp70_m3cpu_mcmd_get_u16_le(req->data_buff.b_data,
							  0U);
		opcode = ((u16)dst[F3RP70_M3CPU_MCMD_WIRE_OFF_MAIN] << 8) |
			 dst[F3RP70_M3CPU_MCMD_WIRE_OFF_SUB];
		if (req_access == F3RP70_M3CPU_MCMD_ACC_LONG &&
		    (opcode == F3RP70_M3CPU_MCMD_DEV_READ ||
		     opcode == F3RP70_M3CPU_MCMD_DEV_RREAD ||
		     opcode == F3RP70_M3CPU_MCMD_SETDEV_WRITE)) {
			/*
			 * Match 4.14 full-buffer WORDSWAP across the entire
			 * 1004-byte response payload (zero-padded beyond wire_len).
			 */
			data_bytes = F3RP70_M3CPU_MCMD_CCA_BYTES -
				     F3RP70_M3CPU_MCMD_OFF_RES_DATA;
			words32 = data_bytes / F3RP70_M3CPU_MCMD_U32_BYTES;
			for (i = 0; i < words32; i++)
				f3rp70_m3cpu_mcmd_wordswap_u32(dst,
							       F3RP70_M3CPU_MCMD_OFF_RES_DATA +
							       i * F3RP70_M3CPU_MCMD_U32_BYTES);
		}
		f3rp70_m3cpu_mcmd_swap_header_pairs(dst);
	} else {
		for (i = 0; i < wire_len; i += 2U) {
			dst[i] = wire[i + 1U];
			dst[i + 1U] = wire[i];
		}
	}

	return 0;
}

bool f3rp70_m3cpu_mcmd_res_matches_req(const struct m3cpu_cmd_request *req,
				       const struct m3cpu_cmd_response *res)
{
	if (!req || !res)
		return false;
	return memcmp(req->com_id, res->com_id, sizeof(req->com_id)) == 0 &&
	       req->main_code == res->main_code &&
	       req->sub_code == res->sub_code;
}
