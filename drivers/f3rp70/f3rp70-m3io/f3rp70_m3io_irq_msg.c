// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

#include "f3rp70_m3io_irq_msg.h"

static long f3rp70_m3io_irq_msg_send_one(const struct f3rp70_m3io_irq_event *event,
					 struct f3rp70_m3io_irq_counters *counters,
					 const struct f3rp70_m3io_irq_sender *sender,
					 s32 channel)
{
	struct f3rp70_m3io_irq_message message = {
		.unit = event->unit,
		.slot = event->slot,
		.channel = channel,
	};
	long error;

	error = sender->send(sender->context, event->qid, F3RP70_M3IO_MSGTYPE,
			     &message, sizeof(message));
	if (error > 0)
		error = -EPROTO;
	if (error) {
		counters->errcnt_io++;
		counters->errcode_io = (u32)error;
		sender->failed(sender->context, error);
	} else {
		counters->sndcnt++;
	}
	return error;
}

long f3rp70_m3io_irq_msg_deliver(const struct f3rp70_m3io_irq_event *event,
				 struct f3rp70_m3io_irq_counters *counters,
				 const struct f3rp70_m3io_irq_sender *sender)
{
	long first_error = 0;
	unsigned int word, bit;
	int attempted = 0;

	if (!event || !counters || !sender || !sender->send || !sender->failed)
		return -EINVAL;
	if (event->qid < 0 || event->unit < 0 ||
	    (unsigned int)event->unit >= F3RP70_BUS_UNITS ||
	    event->slot < 1 || (unsigned int)event->slot > F3RP70_BUS_SLOTS ||
	    !event->words || event->words > F3RP70_BUS_IRQ_MASK_WORDS)
		return -EINVAL;

	for (word = 0; word < event->words; word++) {
		u16 selected = event->status[word] & event->mask[word];

		for (bit = 0; bit < F3RP70_M3IO_WORD_BITS; bit++) {
			long error;

			if (!(selected & (1U << bit)))
				continue;
			attempted = 1;
			error = f3rp70_m3io_irq_msg_send_one(event, counters, sender,
							     (s32)(word * F3RP70_M3IO_WORD_BITS +
								   bit + 1));
			if (!first_error && error)
				first_error = error;
		}
	}
	if (!attempted)
		counters->errcnt_pass++;

	return first_error;
}
