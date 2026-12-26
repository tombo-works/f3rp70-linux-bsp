/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3IO_IRQ_MSG_H
#define F3RP70_M3IO_IRQ_MSG_H

#include "f3rp70_bus.h"

#define F3RP70_M3IO_MSGTYPE	1L
#define F3RP70_M3IO_WORD_BITS	16U

struct f3rp70_m3io_irq_event {
	int qid;
	s32 unit;
	s32 slot;
	unsigned int words;
	u16 status[F3RP70_BUS_IRQ_MASK_WORDS];
	u16 mask[F3RP70_BUS_IRQ_MASK_WORDS];
};

struct f3rp70_m3io_irq_counters {
	u32 sndcnt;
	u16 errcnt_io;
	u16 errcnt_pass;
	u32 errcode_io;
};

struct f3rp70_m3io_irq_message {
	s32 unit;
	s32 slot;
	s32 channel;
};

struct f3rp70_m3io_irq_sender {
	void *context;
	long (*send)(void *context, int qid, long type, const void *text,
		     size_t size);
	void (*failed)(void *context, long error);
};

long f3rp70_m3io_irq_msg_deliver(const struct f3rp70_m3io_irq_event *event,
				 struct f3rp70_m3io_irq_counters *counters,
				 const struct f3rp70_m3io_irq_sender *sender);

#endif
