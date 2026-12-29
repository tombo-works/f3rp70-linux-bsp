// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/build_bug.h>
#include <linux/errno.h>
#else
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#endif

#include "f3rp70_m3cpu_event_ring.h"

static_assert(F3RP70_M3CPU_EVENT_MAX ==
	      F3RP70_M3CPU_RING_BYTES - F3RP70_M3CPU_RING_GUARD_BYTES,
	      "F3RP70_M3CPU_EVENT_MAX must match ring payload minus guard");

static int f3rp70_m3cpu_event_ring_fault(struct f3rp70_m3cpu_event_ring_state *state,
					 const struct f3rp70_m3cpu_event_ring_ops *ops,
					 void *context, int error,
					 enum f3rp70_m3cpu_ring_stage stage,
					 unsigned int ring)
{
	int err = error > 0 ? -EPROTO : error;

#ifdef __KERNEL__
	WRITE_ONCE(state->error, err);
#else
	state->error = err;
#endif
	ops->failed(context, err, stage, ring);
	return err;
}

bool f3rp70_m3cpu_event_ring_valid(const struct f3rp70_m3cpu_event_ring *ring,
				   unsigned int index)
{
	unsigned int start;

	if (!ring || index >= F3RP70_M3CPU_RINGS)
		return false;
	start = f3rp70_m3cpu_event_ring_payload_start(index);
	return ring->number == index + 1 && ring->start == start &&
	       ring->end == start + F3RP70_M3CPU_RING_BYTES - 1 &&
	       ring->push >= ring->start && ring->push <= ring->end &&
	       ring->pop >= ring->start && ring->pop <= ring->end &&
	       !(ring->push & 1) && !(ring->pop & 1);
}

bool f3rp70_m3cpu_event_ring_valid_remote(const struct f3rp70_m3cpu_event_ring *ring,
					  unsigned int index,
					  unsigned int dca_base)
{
	unsigned int start, ring_bytes;

	if (!ring || index >= F3RP70_M3CPU_RINGS || !dca_base ||
	    (dca_base & 1U) ||
	    dca_base + F3RP70_M3CPU_DCA_PAYLOAD >= F3RP70_M3CPU_COM_SIZE)
		return false;
	start = dca_base + F3RP70_M3CPU_DCA_PAYLOAD;
	if (ring->number != index + 1U || ring->start != start ||
	    ring->end < ring->start || ring->end >= F3RP70_M3CPU_COM_SIZE)
		return false;
	ring_bytes = (unsigned int)ring->end - ring->start + 1U;
	return ring_bytes >= F3RP70_M3CPU_RING_GUARD_BYTES + 2U &&
	       !(ring_bytes & 1U) &&
	       ring->push >= ring->start && ring->push <= ring->end &&
	       ring->pop >= ring->start && ring->pop <= ring->end &&
	       !(ring->push & 1U) && !(ring->pop & 1U);
}

int f3rp70_m3cpu_event_ring_plan_push(const struct f3rp70_m3cpu_event_ring *ring,
				      unsigned int size,
				      struct f3rp70_m3cpu_event_push_plan *plan)
{
	unsigned int ring_bytes, used, free_bytes, tail;

	if (!ring || !plan || !size || (size & 1U) ||
	    (ring->start & 1U) || ring->end < ring->start ||
	    ring->end >= F3RP70_M3CPU_COM_SIZE)
		return -EINVAL;
	ring_bytes = (unsigned int)ring->end - ring->start + 1U;
	if (ring_bytes < F3RP70_M3CPU_RING_GUARD_BYTES + 2U ||
	    (ring_bytes & 1U) ||
	    size > ring_bytes - F3RP70_M3CPU_RING_GUARD_BYTES ||
	    ring->push < ring->start || ring->push > ring->end ||
	    ring->pop < ring->start || ring->pop > ring->end ||
	    (ring->push & 1U) || (ring->pop & 1U))
		return -EINVAL;

	used = (ring->push + ring_bytes - ring->pop) % ring_bytes;
	free_bytes = ring_bytes - used;
	/* Keep guard bytes unused so full cannot alias empty (push == pop). */
	if (size + F3RP70_M3CPU_RING_GUARD_BYTES > free_bytes)
		return -EBUSY;

	tail = (unsigned int)ring->end - ring->push + 1U;
	plan->first_offset = ring->push;
	if (size <= tail) {
		plan->first_bytes = size;
		plan->second_offset = ring->start;
		plan->second_bytes = 0;
		plan->next_push = size == tail ? ring->start :
						 (u16)(ring->push + size);
	} else {
		plan->first_bytes = tail;
		plan->second_offset = ring->start;
		plan->second_bytes = size - tail;
		plan->next_push = (u16)(ring->start + plan->second_bytes);
	}
	return 0;
}

static enum f3rp70_m3cpu_event_kind f3rp70_m3cpu_event_ring_kind(unsigned int ring,
								 const unsigned char *event)
{
	if (ring < F3RP70_M3CPU_SLOTS &&
	    event[F3RP70_M3CPU_EVENT_CODE] == F3RP70_M3CPU_SUBUNIT_CODE &&
	    event[F3RP70_M3CPU_EVENT_SUBCODE] == F3RP70_M3CPU_SUBUNIT_SUBCODE)
		return F3RP70_M3CPU_EVENT_SUBUNIT;
	if (ring >= F3RP70_M3CPU_SLOTS &&
	    event[F3RP70_M3CPU_EVENT_CODE] == F3RP70_M3CPU_MEND_CODE &&
	    event[F3RP70_M3CPU_EVENT_SUBCODE] == F3RP70_M3CPU_MEND_SUBCODE)
		return F3RP70_M3CPU_EVENT_COMMAND_END;
	if (ring >= F3RP70_M3CPU_SLOTS &&
	    event[F3RP70_M3CPU_EVENT_CODE] == F3RP70_M3CPU_SIGNAL_CODE &&
	    event[F3RP70_M3CPU_EVENT_SUBCODE] == F3RP70_M3CPU_SIGNAL_SUBCODE)
		return F3RP70_M3CPU_EVENT_SIGNAL;
	return F3RP70_M3CPU_EVENT_OTHER;
}

static int f3rp70_m3cpu_event_ring_drain_one(struct f3rp70_m3cpu_event_ring_state *state,
					     const struct f3rp70_m3cpu_event_ring_ops *ops,
					     void *context,
					     struct f3rp70_m3cpu_event_ring *ring,
					     unsigned int index)
{
	unsigned char event[F3RP70_M3CPU_EVENT_MAX];
	enum f3rp70_m3cpu_event_kind kind;
	unsigned int available, length, i;
	u16 offset;
	int error;

	available = (ring->push + F3RP70_M3CPU_RING_BYTES - ring->pop) %
		    F3RP70_M3CPU_RING_BYTES;
	while (available) {
		offset = ring->pop + F3RP70_M3CPU_EVENT_LENGTH;
		if (offset > ring->end)
			offset = ring->start;
		error = ops->read(context, offset,
				  &event[F3RP70_M3CPU_EVENT_LENGTH]);
		if (error)
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     error,
							     F3RP70_M3CPU_RING_READ_ERROR,
							     index);
		length = event[F3RP70_M3CPU_EVENT_LENGTH];
		if (length < F3RP70_M3CPU_EVENT_HEADER || length > sizeof(event) ||
		    (length & 1) || length > available)
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     -EBADMSG,
							     F3RP70_M3CPU_RING_RECORD_ERROR,
							     index);
		offset = ring->pop;
		for (i = 0; i < length; i++) {
			error = ops->read(context, offset, &event[i]);
			if (error)
				return f3rp70_m3cpu_event_ring_fault(state, ops,
								     context,
								     error,
								     F3RP70_M3CPU_RING_READ_ERROR,
								     index);
			if (++offset > ring->end)
				offset = ring->start;
		}
		if (event[F3RP70_M3CPU_EVENT_LENGTH] != length)
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     -EBADMSG,
							     F3RP70_M3CPU_RING_RECORD_ERROR,
							     index);
		kind = f3rp70_m3cpu_event_ring_kind(index, event);
		if ((kind == F3RP70_M3CPU_EVENT_SIGNAL &&
		     length != F3RP70_M3CPU_SIGNAL_SIZE) ||
		    (kind == F3RP70_M3CPU_EVENT_COMMAND_END &&
		     length != F3RP70_M3CPU_MCOM_EVENT_SIZE))
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     -EBADMSG,
							     F3RP70_M3CPU_RING_RECORD_ERROR,
							     index);
		error = ops->handle(context, kind, index, event, length);
		if (error)
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     error,
							     F3RP70_M3CPU_RING_HANDLER_ERROR,
							     index);
		error = ops->publish_pop(context, index, offset);
		if (error)
			return f3rp70_m3cpu_event_ring_fault(state, ops, context,
							     error,
							     F3RP70_M3CPU_RING_POP_ERROR,
							     index);
		ring->pop = offset;
		available -= length;
		state->processed++;
	}
	return 0;
}

int f3rp70_m3cpu_event_ring_drain(struct f3rp70_m3cpu_event_ring_state *state,
				  const struct f3rp70_m3cpu_event_ring_ops *ops,
				  void *context)
{
	struct f3rp70_m3cpu_event_ring rings[F3RP70_M3CPU_RINGS];
	unsigned int before, i;
	int error;

	if (!state || !ops || !ops->snapshot || !ops->read ||
	    !ops->handle || !ops->publish_pop || !ops->failed)
		return -EINVAL;
	if (state->error)
		return state->error;

	error = ops->snapshot(context, rings);
	if (error)
		return f3rp70_m3cpu_event_ring_fault(state, ops, context, error,
						     F3RP70_M3CPU_RING_SNAPSHOT_ERROR,
						     F3RP70_M3CPU_RINGS);
	for (i = 0; i < F3RP70_M3CPU_RINGS; i++) {
		if (!f3rp70_m3cpu_event_ring_valid(&rings[i], i))
			return f3rp70_m3cpu_event_ring_fault(state, ops,
							     context, -EINVAL,
							     F3RP70_M3CPU_RING_LAYOUT_ERROR,
							     i);
	}

	before = state->processed;
	for (i = 0; i < F3RP70_M3CPU_RINGS; i++) {
		error = f3rp70_m3cpu_event_ring_drain_one(state, ops, context,
							  &rings[i], i);
		if (error)
			return error;
	}
	return (int)(state->processed - before);
}
