// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

#include "f3rp70_m3ras_lr.h"

void f3rp70_m3ras_lr_init(struct f3rp70_m3ras_lr_state *state)
{
	if (!state)
		return;
	state->ready_mask = 0;
}

static void f3rp70_m3ras_lr_record_ng(u8 inv_pos, struct m3ras_lr_status *out)
{
	u8 pos = (u8)~inv_pos;
	unsigned int unit = (pos >> F3RP70_M3RAS_LR_ERR_UNIT_SHIFT) &
			    F3RP70_M3RAS_LR_ERR_UNIT_MASK;
	unsigned int slot = pos & F3RP70_M3RAS_LR_ERR_SLOT_MASK;

	/*
	 * Guard against out-of-range unit nibbles (8..15) before indexing
	 * wire_ng_position[8] (matching legacy 4.14 m3ras_check_LR()).
	 */
	if (unit < F3RP70_M3RAS_LR_UNITS)
		out->wire_ng_position[unit] |= (u16)(1U << slot);
}

int f3rp70_m3ras_lr_eval_slot(struct f3rp70_m3ras_lr_state *state,
			      unsigned int slot, u32 status_word,
			      struct m3ras_lr_status *out)
{
	bool port2_enabled, double_loop, ready1, ready2, fail1, fail2;
	u16 slot_bit;

	if (!state || !out || !slot || slot > F3RP70_M3RAS_LR_SLOTS)
		return -EINVAL;

	/*
	 * ENA, LOOP, RDY1, and RDY2 are active-low:
	 *   ENA  == 0: port 2 enabled (dual-port LR); ENA == 1: port 2 disabled
	 *              (single-port F3LR01 or unused port 2).
	 *   LOOP == 0: double-loop redundancy; LOOP == 1: daisy-chain.
	 *   RDY1/RDY2 == 0: port ready; == 1: not ready.
	 *
	 * Key sticky readiness by physical Unit 0 slot (slot - 1) rather than
	 * legacy 4.14's sequential counter, which failed to increment across
	 * continue when an earlier LR slot was not yet ready.
	 */
	port2_enabled = !(status_word & F3RP70_M3RAS_LR_ENA);
	double_loop = !(status_word & F3RP70_M3RAS_LR_LOOP);
	ready1 = !(status_word & F3RP70_M3RAS_LR_RDY1);
	ready2 = !(status_word & F3RP70_M3RAS_LR_RDY2);

	slot_bit = (u16)(1U << (slot - 1U));
	if (ready1 && (!port2_enabled || ready2))
		state->ready_mask |= slot_bit;

	if (!(state->ready_mask & slot_bit))
		return 0;

	/*
	 * FAIL1/FAIL2 are active-high (1 = fault). When port 2 is disabled
	 * (ENA == 1), FAIL2 is ignored because F3LR02 hardware revisions differ
	 * in its idle value (matching legacy 4.14 f3rp7x_ras.c).
	 *
	 * Equivalent to the 10-case switch in legacy 4.14 m3ras_check_LR():
	 *   - Double-loop with port 2 enabled and only one side failed:
	 *     ring switches to the healthy path -> wire_change = 1.
	 *   - Any other active failure (both sides failed, daisy-chain, or
	 *     port 2 disabled with port 1 failed) -> wire_disconnect = 1.
	 */
	fail1 = !!(status_word & F3RP70_M3RAS_LR_FAIL1);
	fail2 = port2_enabled && !!(status_word & F3RP70_M3RAS_LR_FAIL2);

	if (port2_enabled && double_loop && fail1 != fail2)
		out->wire_change = 1;
	else if (fail1 || fail2)
		out->wire_disconnect = 1;

	if (fail1)
		f3rp70_m3ras_lr_record_ng((u8)((status_word &
						F3RP70_M3RAS_LR_ERR1_MASK) >>
					       F3RP70_M3RAS_LR_ERR1_SHIFT),
					  out);

	if (fail2)
		f3rp70_m3ras_lr_record_ng((u8)(status_word &
					       F3RP70_M3RAS_LR_ERR2_MASK),
					  out);

	return 0;
}
