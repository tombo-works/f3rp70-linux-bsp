/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3RAS_ALARM_H
#define F3RP70_M3RAS_ALARM_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdbool.h>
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

#define F3RP70_M3RAS_FAIL_TYPE		4L
#define F3RP70_M3RAS_HEAT_TYPE		5L
#define F3RP70_M3RAS_FAIL_CONTROL	0x80U
#define F3RP70_M3RAS_FAIL_STATUS	0x01U
#define F3RP70_M3RAS_FAIL_MSG_POWER	0x0001U
#define F3RP70_M3RAS_FAIL_MSG_LINE	0x0002U
#define F3RP70_M3RAS_HEAT_BIT		0x00000002U
#define F3RP70_M3RAS_BATTERY_BIT	0x00008000U

enum f3rp70_m3ras_failure_stage {
	F3RP70_M3RAS_FAIL_LOG,
	F3RP70_M3RAS_HEAT_LOG,
	F3RP70_M3RAS_BATTERY_LOG,
	F3RP70_M3RAS_FAIL_SEND,
	F3RP70_M3RAS_HEAT_SEND,
	F3RP70_M3RAS_FAIL_HW,
	F3RP70_M3RAS_FAILURE_STAGES,
};

enum f3rp70_m3ras_bic_source {
	F3RP70_M3RAS_BIC_POWER,
	F3RP70_M3RAS_BIC_LINE,
};

struct f3rp70_m3ras_hw_ops {
	void *context;
	int (*read_bic_control)(void *context, enum f3rp70_m3ras_bic_source src,
				u8 *value);
	int (*write_bic_control)(void *context, enum f3rp70_m3ras_bic_source src,
				 u8 value);
	int (*read_bic_status)(void *context, enum f3rp70_m3ras_bic_source src,
			       u8 *value);
	int (*write_bic_status)(void *context, enum f3rp70_m3ras_bic_source src,
				u8 value);
	/*
	 * Optional PL ICR alarm callbacks delegated through Level 1 f3rp70-bus;
	 * all three are NULL when PL alarm is not wired.
	 */
	int (*read_alarm_control)(void *context, u32 *value);
	int (*write_alarm_control)(void *context, u32 value);
	int (*read_alarm_status)(void *context, u32 *value);
};

struct f3rp70_m3ras_services {
	void *context;
	int (*log)(void *context, enum f3rp70_m3ras_failure_stage stage,
		   const char *message);
	long (*send)(void *context, int qid, long type,
		     const void *text, size_t size);
	void (*failed)(void *context, enum f3rp70_m3ras_failure_stage stage,
		       long error);
};

struct f3rp70_m3ras_alarm {
	struct f3rp70_m3ras_hw_ops hw;
	struct f3rp70_m3ras_services services;
	int fail_qid;
	int heat_qid;
	bool stopping;
};

int f3rp70_m3ras_alarm_init(struct f3rp70_m3ras_alarm *alarm,
			    const struct f3rp70_m3ras_hw_ops *hw,
			    const struct f3rp70_m3ras_services *services);
int f3rp70_m3ras_alarm_register_fail(struct f3rp70_m3ras_alarm *alarm,
				     int mode, int qid);
int f3rp70_m3ras_alarm_register_heat(struct f3rp70_m3ras_alarm *alarm, int qid);
int f3rp70_m3ras_alarm_enable_monitors(struct f3rp70_m3ras_alarm *alarm);
/*
 * Return 1 when the alarm interrupt was handled, 0 for IRQ_NONE, or a negative
 * errno when hardware masking failed and the caller must mask the IRQ line.
 */
int f3rp70_m3ras_alarm_handle_fail(struct f3rp70_m3ras_alarm *alarm);
int f3rp70_m3ras_alarm_handle_pl(struct f3rp70_m3ras_alarm *alarm);
void f3rp70_m3ras_alarm_stop(struct f3rp70_m3ras_alarm *alarm);

#endif
