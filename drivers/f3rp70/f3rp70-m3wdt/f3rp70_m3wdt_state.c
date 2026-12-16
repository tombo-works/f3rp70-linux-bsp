// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "f3rp70_m3wdt_state.h"
#include "f3rp70_m3wdt_uapi.h"

void f3rp70_m3wdt_state_init(struct f3rp70_m3wdt_state *state)
{
	if (!state)
		return;
	memset(state, 0, sizeof(*state));
	state->mode = M3WDT_MODE_RESET;
	state->timeout_ms = F3RP70_M3WDT_TIMEOUT_DEFAULT_MS;
}

int f3rp70_m3wdt_state_open(struct f3rp70_m3wdt_state *state,
			    bool *stop_timer)
{
	if (!state || !stop_timer)
		return -EINVAL;
	*stop_timer = false;
	if (state->open)
		return -EBUSY;

	state->open = true;
	state->mode = M3WDT_MODE_RESET;
	state->timeout_ms = F3RP70_M3WDT_TIMEOUT_DEFAULT_MS;
	state->remaining_ms = 0;
	state->expired = false;
	/*
	 * 4.14 m3wdt_open() contract: re-opening /dev/m3wdt after a close()
	 * without M3WDT_MODE_CLOSESTOP automatically stops the running WDT and
	 * resets mode/timeout to defaults.
	 */
	if (state->running) {
		state->running = false;
		*stop_timer = true;
	}
	return 0;
}

void f3rp70_m3wdt_state_release(struct f3rp70_m3wdt_state *state,
				bool *stop_timer)
{
	if (!state || !stop_timer)
		return;
	*stop_timer = false;
	state->open = false;
	if (state->running && (state->mode & M3WDT_MODE_CLOSESTOP)) {
		state->running = false;
		state->expired = false;
		state->remaining_ms = 0;
		*stop_timer = true;
	}
}

int f3rp70_m3wdt_state_set_timeout(struct f3rp70_m3wdt_state *state,
				   int timeout_ms)
{
	if (!state)
		return -EINVAL;
	if (timeout_ms < (int)F3RP70_M3WDT_TIMEOUT_MIN_MS ||
	    timeout_ms > (int)F3RP70_M3WDT_TIMEOUT_MAX_MS)
		return -EINVAL;
	state->timeout_ms = (unsigned int)timeout_ms;
	return 0;
}

int f3rp70_m3wdt_state_set_mode(struct f3rp70_m3wdt_state *state, int mode)
{
	if (!state)
		return -EINVAL;
	if (state->running)
		return -EIO;

	switch (mode) {
	case M3WDT_MODE_RESET:
	case M3WDT_MODE_HALT:
	case M3WDT_MODE_SIG:
	case M3WDT_MODE_CLOSESTOP | M3WDT_MODE_RESET:
	case M3WDT_MODE_CLOSESTOP | M3WDT_MODE_HALT:
	case M3WDT_MODE_CLOSESTOP | M3WDT_MODE_SIG:
		state->mode = mode;
		return 0;
	default:
		return -EINVAL;
	}
}

int f3rp70_m3wdt_state_start(struct f3rp70_m3wdt_state *state)
{
	if (!state)
		return -EINVAL;
	if (state->running)
		return -EIO;
	state->running = true;
	state->expired = false;
	state->remaining_ms = state->timeout_ms;
	return 0;
}

int f3rp70_m3wdt_state_keepalive(struct f3rp70_m3wdt_state *state)
{
	if (!state)
		return -EINVAL;
	if (!state->running || state->expired)
		return -EIO;
	state->remaining_ms = state->timeout_ms;
	return 0;
}

int f3rp70_m3wdt_state_stop(struct f3rp70_m3wdt_state *state)
{
	if (!state)
		return -EINVAL;
	if (!state->running)
		return -EIO;
	state->running = false;
	state->expired = false;
	state->remaining_ms = 0;
	return 0;
}

bool f3rp70_m3wdt_state_tick(struct f3rp70_m3wdt_state *state,
			     unsigned int elapsed_ms)
{
	if (!state || !state->running || state->expired)
		return false;
	/*
	 * Keep running = true after setting expired = true so post-expiry
	 * M3WDT_KEEPALIVE fails with -EIO while M3WDT_STOP still succeeds.
	 */
	if (elapsed_ms >= state->remaining_ms) {
		state->remaining_ms = 0;
		state->expired = true;
		return true;
	}
	state->remaining_ms -= elapsed_ms;
	return false;
}

bool f3rp70_m3wdt_state_is_hw(int mode)
{
	int base = mode & F3RP70_M3WDT_MODE_MASK;

	return base == M3WDT_MODE_RESET || base == M3WDT_MODE_HALT;
}

bool f3rp70_m3wdt_state_is_reset(int mode)
{
	return (mode & F3RP70_M3WDT_MODE_MASK) == M3WDT_MODE_RESET;
}
