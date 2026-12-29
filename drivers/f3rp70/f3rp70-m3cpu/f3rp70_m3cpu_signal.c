// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "f3rp70_m3cpu_signal.h"

void f3rp70_m3cpu_signal_encode(unsigned int unit,
				const char name[F3RP70_M3CPU_NAME_LEN],
				u16 data,
				unsigned char out[F3RP70_M3CPU_SIGNAL_SIZE])
{
	unsigned int i;

	memset(out, 0, F3RP70_M3CPU_SIGNAL_SIZE);
	out[F3RP70_M3CPU_EVENT_CODE] = F3RP70_M3CPU_SIGNAL_CODE;
	out[F3RP70_M3CPU_EVENT_LENGTH] = F3RP70_M3CPU_SIGNAL_SIZE;
	out[F3RP70_M3CPU_EVENT_SUBCODE] = F3RP70_M3CPU_SIGNAL_SUBCODE;
	out[F3RP70_M3CPU_SIGNAL_UNIT] = (unsigned char)unit;
	/* COM stores adjacent name bytes swapped: [B A D C F E H G]. */
	for (i = 0; i < F3RP70_M3CPU_NAME_LEN; i += 2) {
		out[F3RP70_M3CPU_SIGNAL_NAME + i] = (unsigned char)name[i + 1];
		out[F3RP70_M3CPU_SIGNAL_NAME + i + 1] = (unsigned char)name[i];
	}
	out[F3RP70_M3CPU_SIGNAL_DLEN] = F3RP70_M3CPU_SIGNAL_DATA_LEN;
	out[F3RP70_M3CPU_SIGNAL_TYPE] = F3RP70_M3CPU_SIGNAL_DATA_TYPE;
	out[F3RP70_M3CPU_SIGNAL_DATA] = (unsigned char)(data & 0xffU);
	out[F3RP70_M3CPU_SIGNAL_DATA + 1] = (unsigned char)(data >> 8);
}

void f3rp70_m3cpu_signal_encode_mcom(unsigned int self_slot, u16 req_id,
				     unsigned char out[F3RP70_M3CPU_MCOM_EVENT_SIZE])
{
	memset(out, 0, F3RP70_M3CPU_MCOM_EVENT_SIZE);
	out[F3RP70_M3CPU_EVENT_CODE] = F3RP70_M3CPU_MEND_CODE;
	out[F3RP70_M3CPU_EVENT_LENGTH] = F3RP70_M3CPU_MCOM_EVENT_SIZE;
	out[F3RP70_M3CPU_EVENT_SUBCODE] = F3RP70_M3CPU_MEND_SUBCODE;
	/*
	 * 4.14 protocol asymmetry: COD_MEND (0x91/0x01) encodes the sender
	 * slot 0-based (self_slot - 1), whereas SIGNAL (0x80/0x03) stores a
	 * 1-based target slot in byte 5 (unit).
	 */
	out[F3RP70_M3CPU_MCOM_SLOT] = (unsigned char)(self_slot - 1U);
	out[F3RP70_M3CPU_MCOM_REQ_ID] = (unsigned char)(req_id & 0xffU);
	out[F3RP70_M3CPU_MCOM_REQ_ID + 1U] = (unsigned char)(req_id >> 8);
}

void f3rp70_m3cpu_signal_encode_subunit(unsigned int unit,
					unsigned char out[F3RP70_M3CPU_SUBUNIT_EVENT_SIZE])
{
	/* Legacy 4.14 M3CMDEVT (LE): code=0x04, len=0x04, rsv=unit, sub=0x00. */
	out[F3RP70_M3CPU_EVENT_CODE] = F3RP70_M3CPU_SUBUNIT_CODE;
	out[F3RP70_M3CPU_EVENT_LENGTH] = F3RP70_M3CPU_SUBUNIT_EVENT_SIZE;
	out[F3RP70_M3CPU_SUBUNIT_UNIT] = (unsigned char)unit;
	out[F3RP70_M3CPU_EVENT_SUBCODE] = F3RP70_M3CPU_SUBUNIT_SUBCODE;
}

int f3rp70_m3cpu_signal_decode(unsigned int slot, const void *event,
			       size_t size, struct f3rp70_m3cpu_message *out)
{
	const unsigned char *bytes = event;
	unsigned int i;

	if (!event || !out || slot < 1 || slot > F3RP70_M3CPU_SLOTS)
		return -EINVAL;
	if (size != F3RP70_M3CPU_SIGNAL_SIZE ||
	    bytes[F3RP70_M3CPU_EVENT_CODE] != F3RP70_M3CPU_SIGNAL_CODE ||
	    bytes[F3RP70_M3CPU_EVENT_LENGTH] != F3RP70_M3CPU_SIGNAL_SIZE ||
	    bytes[F3RP70_M3CPU_EVENT_SUBCODE] != F3RP70_M3CPU_SIGNAL_SUBCODE)
		return -EPROTO;

	memset(out, 0, sizeof(*out));
	out->slot = (s32)slot;
	/* COM name stores adjacent bytes swapped; restore the libm3 order. */
	for (i = 0; i < sizeof(out->name); i += 2) {
		out->name[i] = bytes[F3RP70_M3CPU_SIGNAL_NAME + i + 1];
		out->name[i + 1] = bytes[F3RP70_M3CPU_SIGNAL_NAME + i];
	}
	/* Numeric data is a little-endian u16, not pair-swapped. */
	out->data = bytes[F3RP70_M3CPU_SIGNAL_DATA] |
		    ((u16)bytes[F3RP70_M3CPU_SIGNAL_DATA + 1] << 8);
	return 0;
}
