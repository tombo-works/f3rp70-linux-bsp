/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3WDT_STATE_H
#define F3RP70_M3WDT_STATE_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>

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

/*
 * BIC hardware WDT has a fixed ~1,000 ms expiration window. While software
 * remaining_ms > 0 (configurable 1,000..120,000 ms, default 5,000 ms), the
 * driver kicks the BIC every 10 ms (F3RP70_M3WDT_POLL_MS) and ceases kicking
 * upon software expiration so hardware RESET/HALT triggers cleanly.
 */
#define F3RP70_M3WDT_TIMEOUT_DEFAULT_MS	5000U
#define F3RP70_M3WDT_TIMEOUT_MIN_MS	1000U
#define F3RP70_M3WDT_TIMEOUT_MAX_MS	120000U
#define F3RP70_M3WDT_POLL_MS		10U
#define F3RP70_M3WDT_MODE_MASK		0x0003

struct f3rp70_m3wdt_state {
	bool open;
	bool running;
	bool expired;
	int mode;
	unsigned int timeout_ms;
	unsigned int remaining_ms;
};

void f3rp70_m3wdt_state_init(struct f3rp70_m3wdt_state *state);
int f3rp70_m3wdt_state_open(struct f3rp70_m3wdt_state *state,
			    bool *stop_timer);
void f3rp70_m3wdt_state_release(struct f3rp70_m3wdt_state *state,
				bool *stop_timer);
int f3rp70_m3wdt_state_set_timeout(struct f3rp70_m3wdt_state *state,
				   int timeout_ms);
int f3rp70_m3wdt_state_set_mode(struct f3rp70_m3wdt_state *state, int mode);
int f3rp70_m3wdt_state_start(struct f3rp70_m3wdt_state *state);
int f3rp70_m3wdt_state_keepalive(struct f3rp70_m3wdt_state *state);
int f3rp70_m3wdt_state_stop(struct f3rp70_m3wdt_state *state);
bool f3rp70_m3wdt_state_tick(struct f3rp70_m3wdt_state *state,
			     unsigned int elapsed_ms);
bool f3rp70_m3wdt_state_is_hw(int mode);
bool f3rp70_m3wdt_state_is_reset(int mode);

#endif
