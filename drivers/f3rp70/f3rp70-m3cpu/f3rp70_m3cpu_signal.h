/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3CPU_SIGNAL_H
#define F3RP70_M3CPU_SIGNAL_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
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

#define F3RP70_M3CPU_SLOTS		4U
#define F3RP70_M3CPU_MSGTYPE		2L
#define F3RP70_M3CPU_NAME_LEN		8U
#define F3RP70_M3CPU_EVENT_HEADER	4U
/*
 * Maximum single DCA event length: full 240-byte ring payload minus 2-byte
 * empty/full guard so unknown events in 129..238 B drain safely without
 * latching -EBADMSG and masking SPI 31.
 */
#define F3RP70_M3CPU_EVENT_MAX		238U
#define F3RP70_M3CPU_SUBUNIT_EVENT_SIZE	4U
#define F3RP70_M3CPU_MCOM_EVENT_SIZE	8U
#define F3RP70_M3CPU_SIGNAL_SIZE	22U
#define F3RP70_M3CPU_SIGNAL_DATA_LEN	2U
#define F3RP70_M3CPU_SIGNAL_DATA_TYPE	2U

#define F3RP70_M3CPU_EVENT_CODE		0U
#define F3RP70_M3CPU_EVENT_LENGTH	1U
#define F3RP70_M3CPU_SUBUNIT_UNIT	2U
#define F3RP70_M3CPU_EVENT_SUBCODE	3U
#define F3RP70_M3CPU_MCOM_SLOT		4U
#define F3RP70_M3CPU_MCOM_REQ_ID	6U
#define F3RP70_M3CPU_SIGNAL_UNIT	5U
#define F3RP70_M3CPU_SIGNAL_NAME	8U
#define F3RP70_M3CPU_SIGNAL_DLEN	18U
#define F3RP70_M3CPU_SIGNAL_TYPE	19U
#define F3RP70_M3CPU_SIGNAL_DATA	20U

#define F3RP70_M3CPU_SUBUNIT_CODE	0x04U
#define F3RP70_M3CPU_SUBUNIT_SUBCODE	0x00U
#define F3RP70_M3CPU_MEND_CODE		0x91U
#define F3RP70_M3CPU_MEND_SUBCODE	0x01U
#define F3RP70_M3CPU_SIGNAL_CODE	0x80U
#define F3RP70_M3CPU_SIGNAL_SUBCODE	0x03U

struct f3rp70_m3cpu_message {
	s32 slot;
	unsigned char name[F3RP70_M3CPU_NAME_LEN];
	u16 data;
	u16 reserved;
};

struct f3rp70_m3cpu_sender {
	void *context;
	long (*send)(void *context, int qid, long type, const void *text,
		     size_t size);
	void (*failed)(void *context, long error); /* Optional failure hook. */
};

void f3rp70_m3cpu_signal_encode(unsigned int unit,
				const char name[F3RP70_M3CPU_NAME_LEN],
				u16 data,
				unsigned char out[F3RP70_M3CPU_SIGNAL_SIZE]);
void f3rp70_m3cpu_signal_encode_mcom(unsigned int self_slot, u16 req_id,
				     unsigned char out[F3RP70_M3CPU_MCOM_EVENT_SIZE]);
void f3rp70_m3cpu_signal_encode_subunit(unsigned int unit,
					unsigned char out[F3RP70_M3CPU_SUBUNIT_EVENT_SIZE]);
long f3rp70_m3cpu_signal_notify(int qid, unsigned int slot,
				const void *event, size_t size,
				const struct f3rp70_m3cpu_sender *sender);

#endif
