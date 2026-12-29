/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3CPU_EVENT_RING_H
#define F3RP70_M3CPU_EVENT_RING_H

#include "f3rp70_m3cpu_signal.h"

#ifndef __KERNEL__
#include <stdbool.h>
#endif

#define F3RP70_M3CPU_COM_SIZE		0x8000U
#define F3RP70_M3CPU_RINGS		(F3RP70_M3CPU_SLOTS * 2U)
#define F3RP70_M3CPU_DCA_BASE		0x7700U
#define F3RP70_M3CPU_DCA_STRIDE		256U
#define F3RP70_M3CPU_DCA_PAYLOAD	16U
#define F3RP70_M3CPU_DCA_NUMBER		0U
#define F3RP70_M3CPU_DCA_START		6U
#define F3RP70_M3CPU_DCA_END		8U
#define F3RP70_M3CPU_DCA_PUSH		10U
#define F3RP70_M3CPU_DCA_POP		12U
#define F3RP70_M3CPU_RING_BYTES \
	(F3RP70_M3CPU_DCA_STRIDE - F3RP70_M3CPU_DCA_PAYLOAD)
#define F3RP70_M3CPU_RING_GUARD_BYTES	2U

enum f3rp70_m3cpu_event_kind {
	F3RP70_M3CPU_EVENT_SUBUNIT,
	F3RP70_M3CPU_EVENT_COMMAND_END,
	F3RP70_M3CPU_EVENT_SIGNAL,
	F3RP70_M3CPU_EVENT_OTHER,
};

enum f3rp70_m3cpu_ring_stage {
	F3RP70_M3CPU_RING_SNAPSHOT_ERROR,
	F3RP70_M3CPU_RING_LAYOUT_ERROR,
	F3RP70_M3CPU_RING_READ_ERROR,
	F3RP70_M3CPU_RING_RECORD_ERROR,
	F3RP70_M3CPU_RING_HANDLER_ERROR,
	F3RP70_M3CPU_RING_POP_ERROR,
};

struct f3rp70_m3cpu_event_ring {
	u16 number;
	u16 start;
	u16 end;
	u16 push;
	u16 pop;
};

struct f3rp70_m3cpu_event_push_plan {
	u16 first_offset;
	unsigned int first_bytes;
	u16 second_offset;
	unsigned int second_bytes;
	u16 next_push;
};

struct f3rp70_m3cpu_event_ring_ops {
	int (*snapshot)(void *context,
			struct f3rp70_m3cpu_event_ring rings[F3RP70_M3CPU_RINGS]);
	int (*read)(void *context, unsigned int offset, unsigned char *value);
	int (*handle)(void *context, enum f3rp70_m3cpu_event_kind kind,
		      unsigned int ring, const unsigned char *event,
		      size_t size);
	int (*publish_pop)(void *context, unsigned int ring, u16 pop);
	void (*failed)(void *context, int error,
		       enum f3rp70_m3cpu_ring_stage stage, unsigned int ring);
};

/* Latched fault and processed count across drain calls. */
struct f3rp70_m3cpu_event_ring_state {
	int error;
	unsigned int processed;
};

static inline unsigned int f3rp70_m3cpu_event_ring_payload_start(unsigned int index)
{
	return F3RP70_M3CPU_DCA_BASE + index * F3RP70_M3CPU_DCA_STRIDE +
	       F3RP70_M3CPU_DCA_PAYLOAD;
}

bool f3rp70_m3cpu_event_ring_valid(const struct f3rp70_m3cpu_event_ring *ring,
				   unsigned int index);
bool f3rp70_m3cpu_event_ring_valid_remote(const struct f3rp70_m3cpu_event_ring *ring,
					  unsigned int index,
					  unsigned int dca_base);
int f3rp70_m3cpu_event_ring_plan_push(const struct f3rp70_m3cpu_event_ring *ring,
				      unsigned int size,
				      struct f3rp70_m3cpu_event_push_plan *plan);
int f3rp70_m3cpu_event_ring_drain(struct f3rp70_m3cpu_event_ring_state *state,
				  const struct f3rp70_m3cpu_event_ring_ops *ops,
				  void *context);

#endif
