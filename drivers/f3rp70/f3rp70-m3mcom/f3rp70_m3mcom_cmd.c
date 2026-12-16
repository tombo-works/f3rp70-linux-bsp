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

#include "f3rp70_m3mcom_cmd.h"
#include "f3rp70_m3mcom_dev.h"

#define F3RP70_M3MCOM_VAR_SIZE		0xffffU
#define F3RP70_M3MCOM_MAX_IO_BYTES	128U
#define F3RP70_M3MCOM_CACTL_OFF_BASE	4U
#define F3RP70_M3MCOM_BITS_PER_WORD	16U

/* 4.14 McmdCPUStatus / McmdCPUInfo fixed RP70 wire response constants. */
#define F3RP70_M3MCOM_CPU_READY		0U
#define F3RP70_M3MCOM_PRG_RUN		1U
#define F3RP70_M3MCOM_CPUTYPE_RP70	0x0013U
#define F3RP70_M3MCOM_STATUS_OFF_CPU	0U
#define F3RP70_M3MCOM_STATUS_OFF_PRG	2U
#define F3RP70_M3MCOM_STATUS_RES_SIZE \
	(F3RP70_M3MCOM_ERR_CODE_BYTES + 2U * F3RP70_M3MCOM_WORD_BYTES)

/* 01-02 system info response payload offsets. */
#define F3RP70_M3MCOM_SYS_OFF_ID	0U
#define F3RP70_M3MCOM_SYS_OFF_REV	16U
#define F3RP70_M3MCOM_SYS_OFF_CPUTYPE	24U
#define F3RP70_M3MCOM_SYS_OFF_RSV0	26U
#define F3RP70_M3MCOM_SYS_OFF_BUFSZ	28U
#define F3RP70_M3MCOM_SYS_OFF_RSV1	30U
#define F3RP70_M3MCOM_SYS_OFF_CPUNO	32U
#define F3RP70_M3MCOM_SYS_RES_SIZE \
	(F3RP70_M3MCOM_ERR_CODE_BYTES + F3RP70_M3MCOM_SYS_OFF_CPUNO + \
	 F3RP70_M3MCOM_WORD_BYTES)

/*
 * 01-03 module table layout (4B request: 2B unit + 2B reserved; 16 slots x 10B).
 * MOD descriptors count input as 2B/word and output as 4B/word (16b data + 16b mask).
 */
#define F3RP70_M3MCOM_MOD_REQ_BYTES	4U
#define F3RP70_M3MCOM_MOD_ENT_BYTES	10U
#define F3RP70_M3MCOM_MOD_OFF_TYPE	4U
#define F3RP70_M3MCOM_MOD_OFF_SUBTYPE	6U
#define F3RP70_M3MCOM_MOD_OFF_RELAY	8U
#define F3RP70_M3MCOM_MOD_RES_SIZE \
	(F3RP70_M3MCOM_ERR_CODE_BYTES + \
	 F3RP70_M3MCOM_SLOTS * F3RP70_M3MCOM_MOD_ENT_BYTES)

/* 02-01/02-02 binary RTC payload offsets (+6 and +14 are legacy reserved words). */
#define F3RP70_M3MCOM_RTC_SET_BIT	0x8000U
#define F3RP70_M3MCOM_RTC_VAL_MASK	0x7fffU
#define F3RP70_M3MCOM_RTC_WRITE_REQ_BYTES 16U
#define F3RP70_M3MCOM_RTC_BIN_BYTES	20U
#define F3RP70_M3MCOM_RTC_ASC_BYTES	20U
#define F3RP70_M3MCOM_RTC_OFF_YEAR	0U
#define F3RP70_M3MCOM_RTC_OFF_MONTH	2U
#define F3RP70_M3MCOM_RTC_OFF_DAY	4U
#define F3RP70_M3MCOM_RTC_OFF_HOUR	8U
#define F3RP70_M3MCOM_RTC_OFF_MINUTE	10U
#define F3RP70_M3MCOM_RTC_OFF_SECOND	12U
#define F3RP70_M3MCOM_RTC_OFF_WEEK	16U
#define F3RP70_M3MCOM_RTC_RES_SIZE \
	(F3RP70_M3MCOM_ERR_CODE_BYTES + F3RP70_M3MCOM_RTC_BIN_BYTES)
#define F3RP70_M3MCOM_RTC_ASC_RES_SIZE \
	(F3RP70_M3MCOM_ERR_CODE_BYTES + F3RP70_M3MCOM_RTC_ASC_BYTES)

/* 02-11/02-12 ASCII RTC wire layout: "YY/MM/DDHH:MM:SS+000" (4.14 fixed "+000"). */
#define F3RP70_M3MCOM_RTC_ASC_YEAR	0U
#define F3RP70_M3MCOM_RTC_ASC_SEP1	2U
#define F3RP70_M3MCOM_RTC_ASC_MONTH	3U
#define F3RP70_M3MCOM_RTC_ASC_SEP2	5U
#define F3RP70_M3MCOM_RTC_ASC_DAY	6U
#define F3RP70_M3MCOM_RTC_ASC_HOUR	8U
#define F3RP70_M3MCOM_RTC_ASC_COLON1	10U
#define F3RP70_M3MCOM_RTC_ASC_MINUTE	11U
#define F3RP70_M3MCOM_RTC_ASC_COLON2	13U
#define F3RP70_M3MCOM_RTC_ASC_SECOND	14U
#define F3RP70_M3MCOM_RTC_ASC_TZ	16U
#define F3RP70_M3MCOM_RTC_ASC_TZ_BYTES	4U
#define F3RP70_M3MCOM_RTC_ASC_TZ_STR	"+000"

/* 05-01/05-02 direct I/O register request payload offsets. */
#define F3RP70_M3MCOM_IO_OFF_TYPE	0U
#define F3RP70_M3MCOM_IO_OFF_UNIT	2U
#define F3RP70_M3MCOM_IO_OFF_SLOT	4U
#define F3RP70_M3MCOM_IO_OFF_REGKIND	6U
#define F3RP70_M3MCOM_IO_OFF_DTPTR	8U
#define F3RP70_M3MCOM_IO_OFF_NUM	10U
#define F3RP70_M3MCOM_IO_HDR_BYTES	12U

static const u8 f3rp70_m3mcom_cmd_daycnt[12] = {
	31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
};

/*
 * Legacy 16-bit big-endian ASCII strings (SYS_ID, SYS_REV, 02-11/12 RTC) swap
 * each 2-byte pair on little-endian ARM.
 */
static void f3rp70_m3mcom_cmd_bswap16_copy(u8 *dst, const u8 *src, size_t bytes)
{
	size_t i;

	for (i = 0; i < bytes; i += F3RP70_M3MCOM_WORD_BYTES) {
		dst[i] = src[i + 1U];
		dst[i + 1U] = src[i];
	}
}

/* Validate Gregorian date (2000..2099) and compute weekday via Sakamoto's formula. */
static int f3rp70_m3mcom_cmd_calc_week(struct f3rp70_m3mcom_rtc_time *tm)
{
	static const u8 month_off[12] = {
		0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4,
	};
	int leap, max_day, y;

	if (tm->year < 0 || tm->year > 99)
		return -EINVAL;
	leap = !(tm->year % 4);
	if (tm->month < 1 || tm->month > 12 || tm->day < 1)
		return -EINVAL;
	max_day = f3rp70_m3mcom_cmd_daycnt[tm->month - 1] +
		  (tm->month == 2 ? leap : 0);
	if (tm->day > max_day)
		return -EINVAL;

	y = F3RP70_M3MCOM_RTC_BASE_YEAR + tm->year - (tm->month < 3 ? 1 : 0);
	tm->week = (y + y / 4 - y / 100 + y / 400 +
		    month_off[tm->month - 1] + tm->day) % 7;
	return 0;
}

static int f3rp70_m3mcom_cmd_check_time(const struct f3rp70_m3mcom_rtc_time *tm)
{
	if (tm->hour < 0 || tm->hour > 23 || tm->minute < 0 ||
	    tm->minute > 59 || tm->second < 0 || tm->second > 59)
		return -EINVAL;
	return 0;
}

static int f3rp70_m3mcom_cmd_norm_year(int year)
{
	if (year < 0)
		return 0;
	if (year >= F3RP70_M3MCOM_RTC_YEAR_MOD)
		return year % F3RP70_M3MCOM_RTC_YEAR_MOD;
	return year;
}

static void f3rp70_m3mcom_cmd_put_digit2(u8 *dst, int val)
{
	val = f3rp70_m3mcom_cmd_norm_year(val);
	dst[0] = (u8)('0' + (val / 10));
	dst[1] = (u8)('0' + (val % 10));
}

static int f3rp70_m3mcom_cmd_get_digit2(const u8 *src)
{
	if (src[0] < '0' || src[0] > '9' || src[1] < '0' || src[1] > '9')
		return -EINVAL;
	return (int)(src[0] - '0') * 10 + (int)(src[1] - '0');
}

/*
 * Parse a peer module's CACTL request/response control descriptors for this
 * CPU slot. Enforces >=20B area size and 4-byte/2-byte alignment required by
 * bank-1 BIC word/dword transfers in f3rp70_m3mcom_server_handle_io().
 */
int f3rp70_m3mcom_cmd_build_io_entry(u8 unit, u8 slot, u16 mod_type,
				     u16 subtype, u32 mod_addr,
				     u16 req_coms, u16 res_coms,
				     unsigned int self_cpu,
				     const u16 req_cactl[F3RP70_M3MCOM_CACTL_WORDS],
				     const u16 res_cactl[F3RP70_M3MCOM_CACTL_WORDS],
				     struct f3rp70_m3mcom_poll_entry *out)
{
	unsigned int idx;
	u16 req_st, req_en, res_st, res_en;
	u32 req_size, res_size, req_flag_off, res_flag_off;

	if (!req_cactl || !res_cactl || !out ||
	    self_cpu < 1U || self_cpu > F3RP70_M3MCOM_CPU_SLOTS)
		return -EINVAL;

	idx = self_cpu - 1U;
	req_st = req_cactl[F3RP70_M3MCOM_CACTL_OFF_BASE + idx * 2U];
	req_en = req_cactl[F3RP70_M3MCOM_CACTL_OFF_BASE + idx * 2U + 1U];
	res_st = res_cactl[F3RP70_M3MCOM_CACTL_OFF_BASE + idx * 2U];
	res_en = res_cactl[F3RP70_M3MCOM_CACTL_OFF_BASE + idx * 2U + 1U];
	if (req_en < req_st || res_en < res_st)
		return -EPROTO;

	req_size = (u32)req_en - (u32)req_st + 1U;
	res_size = (u32)res_en - (u32)res_st + 1U;
	req_flag_off = (u32)req_coms + idx * F3RP70_M3MCOM_WORD_BYTES;
	res_flag_off = (u32)res_coms + idx * F3RP70_M3MCOM_WORD_BYTES;
	if (req_size < F3RP70_M3MCOM_RES_HDR_BYTES ||
	    req_size > F3RP70_M3MCOM_FRAME_MAX ||
	    res_size < F3RP70_M3MCOM_RES_HDR_BYTES ||
	    res_size > F3RP70_M3MCOM_FRAME_MAX ||
	    ((mod_addr + req_st) & 3U) || ((mod_addr + res_st) & 3U) ||
	    ((mod_addr + req_flag_off) & 1U) || ((mod_addr + res_flag_off) & 1U))
		return -EPROTO;

	memset(out, 0, sizeof(*out));
	out->unit = unit;
	out->slot = slot;
	out->is_cpu = (unit == 0 && slot >= 1U &&
		       slot <= F3RP70_M3MCOM_CPU_SLOTS &&
		       (mod_type & F3RP70_M3MCOM_TYP_CPU_MASK) ==
		       F3RP70_M3MCOM_TYP_CPU);
	out->module_info = subtype;
	out->type = F3RP70_M3MCOM_TARGET_IO;
	out->req_flag_off = req_flag_off;
	out->res_flag_off = res_flag_off;
	out->req_area_off = req_st;
	out->res_area_off = res_st;
	out->req_size = req_size;
	out->res_size = res_size;
	out->proc_req_flag = mod_addr + out->req_flag_off;
	out->proc_res_flag = mod_addr + out->res_flag_off;
	out->proc_req_area = mod_addr + out->req_area_off;
	out->proc_res_area = mod_addr + out->res_area_off;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_sys_info(const struct f3rp70_m3mcom_ops *ops,
				      u8 dest_slot, u8 *rp, u16 *res_size)
{
	struct f3rp70_m3mcom_sys_info sys;

	memset(&sys, 0, sizeof(sys));
	if (!ops->get_system || ops->get_system(ops->context, &sys))
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	f3rp70_m3mcom_cmd_bswap16_copy(rp + F3RP70_M3MCOM_SYS_OFF_ID,
				       sys.sys_id, sizeof(sys.sys_id));
	f3rp70_m3mcom_cmd_bswap16_copy(rp + F3RP70_M3MCOM_SYS_OFF_REV,
				       sys.sys_rev, sizeof(sys.sys_rev));
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_SYS_OFF_CPUTYPE,
				  F3RP70_M3MCOM_CPUTYPE_RP70);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_SYS_OFF_RSV0, 0);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_SYS_OFF_BUFSZ,
				  F3RP70_M3MCOM_FRAME_MAX);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_SYS_OFF_RSV1, 0);
	/* 4.14 McmdCPUInfo echoes request header byte 13 (dest_slot) as CPUNO. */
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_SYS_OFF_CPUNO, dest_slot);
	*res_size = F3RP70_M3MCOM_SYS_RES_SIZE;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_sys_mod_info(const struct f3rp70_m3mcom_ops *ops,
					  const u8 *rq, u8 *rp, u16 *res_size)
{
	u16 unit = f3rp70_m3mcom_cmd_get_u16(rq);
	unsigned int s;

	if (unit >= F3RP70_M3MCOM_UNITS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (!ops->read_module)
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	for (s = 0; s < F3RP70_M3MCOM_SLOTS; s++) {
		struct f3rp70_m3mcom_mod_info mod;
		u8 *dst = rp + s * F3RP70_M3MCOM_MOD_ENT_BYTES;
		u16 rly;

		memset(&mod, 0, sizeof(mod));
		if (ops->read_module(ops->context, unit, s + 1U, &mod))
			return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
		f3rp70_m3mcom_cmd_put_u32(dst, mod.name);
		f3rp70_m3mcom_cmd_put_u16(dst + F3RP70_M3MCOM_MOD_OFF_TYPE,
					  mod.type);
		f3rp70_m3mcom_cmd_put_u16(dst + F3RP70_M3MCOM_MOD_OFF_SUBTYPE,
					  mod.subtype);
		rly = (u16)(((mod.input_bytes / F3RP70_M3MCOM_MOD_IN_B_PER_W) +
			     (mod.output_bytes / F3RP70_M3MCOM_MOD_OUT_B_PER_W)) *
			    F3RP70_M3MCOM_BITS_PER_WORD);
		f3rp70_m3mcom_cmd_put_u16(dst + F3RP70_M3MCOM_MOD_OFF_RELAY,
					  rly);
	}
	*res_size = F3RP70_M3MCOM_MOD_RES_SIZE;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_handle_sys(const struct f3rp70_m3mcom_ops *ops,
					u8 sub, const u8 *rq, u8 dest_slot,
					u8 *rp, u16 *res_size)
{
	u16 err_f = 0;
	u16 alm[F3RP70_M3MCOM_ALM_WORDS];
	unsigned int i;

	switch (sub) {
	case F3RP70_M3MCOM_SUB_SYS_STATUS:
		f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_STATUS_OFF_CPU,
					  F3RP70_M3MCOM_CPU_READY);
		f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_STATUS_OFF_PRG,
					  F3RP70_M3MCOM_PRG_RUN);
		*res_size = F3RP70_M3MCOM_STATUS_RES_SIZE;
		return 0;
	case F3RP70_M3MCOM_SUB_SYS_INFO:
		return f3rp70_m3mcom_cmd_sys_info(ops, dest_slot, rp, res_size);
	case F3RP70_M3MCOM_SUB_SYS_MOD_INFO:
		return f3rp70_m3mcom_cmd_sys_mod_info(ops, rq, rp, res_size);
	case F3RP70_M3MCOM_SUB_SYS_ERR_FACTOR:
		if (!ops->read_factors ||
		    ops->read_factors(ops->context, &err_f, NULL))
			return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
		f3rp70_m3mcom_cmd_put_u16(rp, err_f);
		*res_size = F3RP70_M3MCOM_ERR_CODE_BYTES +
			    F3RP70_M3MCOM_WORD_BYTES;
		return 0;
	case F3RP70_M3MCOM_SUB_SYS_ALM_FACTOR:
		memset(alm, 0, sizeof(alm));
		if (!ops->read_factors ||
		    ops->read_factors(ops->context, NULL, alm))
			return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
		for (i = 0; i < F3RP70_M3MCOM_ALM_WORDS; i++)
			f3rp70_m3mcom_cmd_put_u16(rp + i * F3RP70_M3MCOM_WORD_BYTES,
						  alm[i]);
		*res_size = (u16)(F3RP70_M3MCOM_ERR_CODE_BYTES +
				  F3RP70_M3MCOM_ALM_WORDS *
				  F3RP70_M3MCOM_WORD_BYTES);
		return 0;
	default:
		return F3RP70_M3MCOM_MCMD_ERR_BAD_CMD;
	}
}

static u16 f3rp70_m3mcom_cmd_rtc_read(const struct f3rp70_m3mcom_ops *ops,
				      u8 *rp, u16 *res_size)
{
	struct f3rp70_m3mcom_rtc_time tm;

	memset(&tm, 0, sizeof(tm));
	if (!ops->read_rtc || ops->read_rtc(ops->context, &tm))
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	memset(rp, 0, F3RP70_M3MCOM_RTC_BIN_BYTES);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_YEAR,
				  (u16)f3rp70_m3mcom_cmd_norm_year(tm.year));
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_MONTH,
				  (u16)tm.month);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_DAY, (u16)tm.day);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_HOUR,
				  (u16)tm.hour);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_MINUTE,
				  (u16)tm.minute);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_SECOND,
				  (u16)tm.second);
	f3rp70_m3mcom_cmd_put_u16(rp + F3RP70_M3MCOM_RTC_OFF_WEEK,
				  (u16)tm.week);
	*res_size = F3RP70_M3MCOM_RTC_RES_SIZE;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_rtc_write(const struct f3rp70_m3mcom_ops *ops,
				       const u8 *rq)
{
	struct f3rp70_m3mcom_rtc_time tm;
	u16 raw_y = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_YEAR);
	u16 raw_h = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_HOUR);
	bool set_date = (raw_y & F3RP70_M3MCOM_RTC_SET_BIT) != 0;
	bool set_time = (raw_h & F3RP70_M3MCOM_RTC_SET_BIT) != 0;

	memset(&tm, 0, sizeof(tm));
	tm.year = raw_y & F3RP70_M3MCOM_RTC_VAL_MASK;
	tm.month = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_MONTH);
	tm.day = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_DAY);
	tm.hour = raw_h & F3RP70_M3MCOM_RTC_VAL_MASK;
	tm.minute = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_MINUTE);
	tm.second = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_RTC_OFF_SECOND);
	if (set_date && f3rp70_m3mcom_cmd_calc_week(&tm))
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (set_time && f3rp70_m3mcom_cmd_check_time(&tm))
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (!ops->write_rtc ||
	    ops->write_rtc(ops->context, &tm, set_date, set_time))
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_rtc_ascii_read(const struct f3rp70_m3mcom_ops *ops,
					    u8 *rp, u16 *res_size)
{
	struct f3rp70_m3mcom_rtc_time tm;
	u8 ascii[F3RP70_M3MCOM_RTC_ASC_BYTES];

	memset(&tm, 0, sizeof(tm));
	if (!ops->read_rtc || ops->read_rtc(ops->context, &tm))
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_YEAR],
				     tm.year);
	ascii[F3RP70_M3MCOM_RTC_ASC_SEP1] = '/';
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_MONTH],
				     tm.month);
	ascii[F3RP70_M3MCOM_RTC_ASC_SEP2] = '/';
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_DAY], tm.day);
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_HOUR],
				     tm.hour);
	ascii[F3RP70_M3MCOM_RTC_ASC_COLON1] = ':';
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_MINUTE],
				     tm.minute);
	ascii[F3RP70_M3MCOM_RTC_ASC_COLON2] = ':';
	f3rp70_m3mcom_cmd_put_digit2(&ascii[F3RP70_M3MCOM_RTC_ASC_SECOND],
				     tm.second);
	memcpy(&ascii[F3RP70_M3MCOM_RTC_ASC_TZ], F3RP70_M3MCOM_RTC_ASC_TZ_STR,
	       F3RP70_M3MCOM_RTC_ASC_TZ_BYTES);
	f3rp70_m3mcom_cmd_bswap16_copy(rp, ascii, sizeof(ascii));
	*res_size = F3RP70_M3MCOM_RTC_ASC_RES_SIZE;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_rtc_ascii_write(const struct f3rp70_m3mcom_ops *ops,
					     const u8 *rq)
{
	struct f3rp70_m3mcom_rtc_time tm;
	u8 ascii[F3RP70_M3MCOM_RTC_ASC_BYTES];
	bool set_date = false, set_time = false;

	memset(&tm, 0, sizeof(tm));
	f3rp70_m3mcom_cmd_bswap16_copy(ascii, rq, sizeof(ascii));
	if (ascii[F3RP70_M3MCOM_RTC_ASC_YEAR] != ' ') {
		set_date = true;
		if (ascii[F3RP70_M3MCOM_RTC_ASC_SEP1] != '/' ||
		    ascii[F3RP70_M3MCOM_RTC_ASC_SEP2] != '/')
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		tm.year = f3rp70_m3mcom_cmd_get_digit2(ascii +
						       F3RP70_M3MCOM_RTC_ASC_YEAR);
		tm.month = f3rp70_m3mcom_cmd_get_digit2(ascii +
							F3RP70_M3MCOM_RTC_ASC_MONTH);
		tm.day = f3rp70_m3mcom_cmd_get_digit2(ascii +
						      F3RP70_M3MCOM_RTC_ASC_DAY);
		if (f3rp70_m3mcom_cmd_calc_week(&tm))
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	}
	if (ascii[F3RP70_M3MCOM_RTC_ASC_HOUR] != ' ') {
		set_time = true;
		if (ascii[F3RP70_M3MCOM_RTC_ASC_COLON1] != ':' ||
		    ascii[F3RP70_M3MCOM_RTC_ASC_COLON2] != ':')
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		tm.hour = f3rp70_m3mcom_cmd_get_digit2(ascii +
						       F3RP70_M3MCOM_RTC_ASC_HOUR);
		tm.minute = f3rp70_m3mcom_cmd_get_digit2(ascii +
							 F3RP70_M3MCOM_RTC_ASC_MINUTE);
		tm.second = f3rp70_m3mcom_cmd_get_digit2(ascii +
							 F3RP70_M3MCOM_RTC_ASC_SECOND);
		if (f3rp70_m3mcom_cmd_check_time(&tm))
			return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	}
	if (!ops->write_rtc ||
	    ops->write_rtc(ops->context, &tm, set_date, set_time))
		return F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS;
	return 0;
}

static u16 f3rp70_m3mcom_cmd_handle_rtc(const struct f3rp70_m3mcom_ops *ops,
					u8 sub, const u8 *rq, u8 *rp,
					u16 *res_size)
{
	switch (sub) {
	case F3RP70_M3MCOM_SUB_RTC_READ:
		return f3rp70_m3mcom_cmd_rtc_read(ops, rp, res_size);
	case F3RP70_M3MCOM_SUB_RTC_WRITE:
		return f3rp70_m3mcom_cmd_rtc_write(ops, rq);
	case F3RP70_M3MCOM_SUB_RTC_ASCII_READ:
		return f3rp70_m3mcom_cmd_rtc_ascii_read(ops, rp, res_size);
	case F3RP70_M3MCOM_SUB_RTC_ASCII_WRITE:
		return f3rp70_m3mcom_cmd_rtc_ascii_write(ops, rq);
	default:
		return F3RP70_M3MCOM_MCMD_ERR_BAD_CMD;
	}
}

static u16 f3rp70_m3mcom_cmd_handle_io(const struct f3rp70_m3mcom_ops *ops,
				       u8 sub, const u8 *rq, u16 rq_size,
				       u8 *rp, u16 *res_size)
{
	u16 type, unit, slot, regkind, dtptr, num;
	u32 bytes;
	int ret;

	if (rq_size < F3RP70_M3MCOM_IO_HDR_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BUFSIZE_MIN;

	type = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_TYPE);
	unit = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_UNIT);
	slot = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_SLOT);
	regkind = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_REGKIND);
	dtptr = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_DTPTR);
	num = f3rp70_m3mcom_cmd_get_u16(rq + F3RP70_M3MCOM_IO_OFF_NUM);

	if (regkind != F3RP70_M3MCOM_REG_DATA)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (!num || (u32)num * (u32)type > F3RP70_M3MCOM_MAX_IO_BYTES)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	bytes = (u32)num * (u32)type;
	if (sub == F3RP70_M3MCOM_SUB_IO_WRITE &&
	    rq_size != F3RP70_M3MCOM_IO_HDR_BYTES + bytes)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (unit >= F3RP70_M3MCOM_UNITS || slot < 1U ||
	    slot > F3RP70_M3MCOM_SLOTS)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	if (type != F3RP70_M3MCOM_ACC_WORD && type != F3RP70_M3MCOM_ACC_LONG)
		return F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE;

	if (sub == F3RP70_M3MCOM_SUB_IO_READ) {
		if (!ops->read_io_reg)
			return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
		ret = ops->read_io_reg(ops->context, unit, slot, type,
				       dtptr, num, rp);
		if (ret)
			return ret == F3RP70_M3MCOM_IO_ERR_NO_MODULE ?
			       F3RP70_M3MCOM_MCMD_ERR_NO_MODULE :
			       F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		*res_size = (u16)(F3RP70_M3MCOM_ERR_CODE_BYTES + bytes);
		return 0;
	}

	if (!ops->write_io_reg)
		return F3RP70_M3MCOM_MCMD_ERR_NO_MODULE;
	ret = ops->write_io_reg(ops->context, unit, slot, type,
				dtptr, num, rq + F3RP70_M3MCOM_IO_HDR_BYTES);
	if (ret)
		return ret == F3RP70_M3MCOM_IO_ERR_NO_MODULE ?
		       F3RP70_M3MCOM_MCMD_ERR_NO_MODULE :
		       F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
	return 0;
}

struct f3rp70_m3mcom_cmd_spec {
	u8 main_code;
	u8 sub_code;
	u16 fixed_size;
};

static const struct f3rp70_m3mcom_cmd_spec f3rp70_m3mcom_cmd_table[] = {
	{ F3RP70_M3MCOM_MAIN_SYS, F3RP70_M3MCOM_SUB_SYS_STATUS, 0U },
	{ F3RP70_M3MCOM_MAIN_SYS, F3RP70_M3MCOM_SUB_SYS_INFO, 0U },
	{ F3RP70_M3MCOM_MAIN_SYS, F3RP70_M3MCOM_SUB_SYS_MOD_INFO,
	  F3RP70_M3MCOM_MOD_REQ_BYTES },
	{ F3RP70_M3MCOM_MAIN_SYS, F3RP70_M3MCOM_SUB_SYS_ERR_FACTOR, 0U },
	{ F3RP70_M3MCOM_MAIN_SYS, F3RP70_M3MCOM_SUB_SYS_ALM_FACTOR, 0U },
	{ F3RP70_M3MCOM_MAIN_RTC, F3RP70_M3MCOM_SUB_RTC_READ, 0U },
	{ F3RP70_M3MCOM_MAIN_RTC, F3RP70_M3MCOM_SUB_RTC_WRITE,
	  F3RP70_M3MCOM_RTC_WRITE_REQ_BYTES },
	{ F3RP70_M3MCOM_MAIN_RTC, F3RP70_M3MCOM_SUB_RTC_ASCII_READ, 0U },
	{ F3RP70_M3MCOM_MAIN_RTC, F3RP70_M3MCOM_SUB_RTC_ASCII_WRITE,
	  F3RP70_M3MCOM_RTC_ASC_BYTES },
	{ F3RP70_M3MCOM_MAIN_PRG, F3RP70_M3MCOM_SUB_PRG_STOP, 0U },
	{ F3RP70_M3MCOM_MAIN_PRG, F3RP70_M3MCOM_SUB_PRG_RUN, 0U },
	{ F3RP70_M3MCOM_MAIN_IO, F3RP70_M3MCOM_SUB_IO_READ,
	  F3RP70_M3MCOM_IO_HDR_BYTES },
	{ F3RP70_M3MCOM_MAIN_IO, F3RP70_M3MCOM_SUB_IO_WRITE,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_CFG, F3RP70_M3MCOM_SUB_CFG_DUMMY, 0U },
	{ F3RP70_M3MCOM_MAIN_INIT, F3RP70_M3MCOM_SUB_INIT_START, 0U },
	{ F3RP70_M3MCOM_MAIN_INIT, F3RP70_M3MCOM_SUB_INIT_END, 0U },
	{ F3RP70_M3MCOM_MAIN_INIT, F3RP70_M3MCOM_SUB_INIT_RESET, 0U },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_READ,
	  F3RP70_M3MCOM_DEV_RW_HDR_BYTES },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_WRITE,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_RAND_READ,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_RAND_WRITE,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_FILL_WRITE,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_LARGE_READ,
	  F3RP70_M3MCOM_DEV_RW_HDR_BYTES },
	{ F3RP70_M3MCOM_MAIN_DEV, F3RP70_M3MCOM_SUB_DEV_LARGE_WRITE,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_FORCE, F3RP70_M3MCOM_SUB_FORCE_SET_ADD,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_FORCE, F3RP70_M3MCOM_SUB_FORCE_SET_DEL,
	  F3RP70_M3MCOM_VAR_SIZE },
	{ F3RP70_M3MCOM_MAIN_FORCE, F3RP70_M3MCOM_SUB_FORCE_SET_CLR, 0U },
};

void f3rp70_m3mcom_cmd_build_error_res(const u8 req[F3RP70_M3MCOM_FRAME_MAX],
				       u8 res[F3RP70_M3MCOM_FRAME_MAX],
				       u16 err_code)
{
	if (!req || !res)
		return;
	memset(res, 0, F3RP70_M3MCOM_RES_HDR_BYTES);
	memcpy(res, req, F3RP70_M3MCOM_OFF_DATA_SIZE);
	f3rp70_m3mcom_cmd_put_u16(res + F3RP70_M3MCOM_OFF_DATA_SIZE,
				  F3RP70_M3MCOM_ERR_CODE_BYTES);
	f3rp70_m3mcom_cmd_put_u16(res + F3RP70_M3MCOM_OFF_ERR_CODE, err_code);
}

void f3rp70_m3mcom_cmd_exec(const struct f3rp70_m3mcom_ops *ops,
			    struct f3rp70_m3mcom_cmd_work *work,
			    const u8 req[F3RP70_M3MCOM_FRAME_MAX],
			    u8 res[F3RP70_M3MCOM_FRAME_MAX],
			    u32 max_res_size)
{
	const struct f3rp70_m3mcom_cmd_spec *spec = NULL;
	const u8 *rq = req + F3RP70_M3MCOM_REQ_HDR_BYTES;
	u8 *rp = res + F3RP70_M3MCOM_RES_HDR_BYTES;
	u8 main_code, sub_code, dest_slot;
	u16 rq_size, res_size = F3RP70_M3MCOM_ERR_CODE_BYTES, err_code = 0;
	size_t i;

	if (!ops || !work || !req || !res)
		return;

	memset(res, 0, F3RP70_M3MCOM_RES_HDR_BYTES);
	memcpy(res, req, F3RP70_M3MCOM_OFF_DATA_SIZE);

	main_code = req[F3RP70_M3MCOM_OFF_MAIN_CODE];
	sub_code = req[F3RP70_M3MCOM_OFF_SUB_CODE];
	dest_slot = req[F3RP70_M3MCOM_OFF_DEST_SLOT];
	rq_size = f3rp70_m3mcom_cmd_get_u16(req + F3RP70_M3MCOM_OFF_DATA_SIZE);

	for (i = 0; i < ARRAY_SIZE(f3rp70_m3mcom_cmd_table); i++) {
		if (f3rp70_m3mcom_cmd_table[i].main_code == main_code &&
		    f3rp70_m3mcom_cmd_table[i].sub_code == sub_code) {
			spec = &f3rp70_m3mcom_cmd_table[i];
			break;
		}
	}
	if (!spec) {
		err_code = F3RP70_M3MCOM_MCMD_ERR_BAD_CMD;
		goto out;
	}
	if (rq_size > F3RP70_M3MCOM_REQ_DATA_MAX ||
	    (spec->fixed_size != F3RP70_M3MCOM_VAR_SIZE &&
	     spec->fixed_size != rq_size)) {
		err_code = F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM;
		goto out;
	}

	switch (main_code) {
	case F3RP70_M3MCOM_MAIN_SYS:
		err_code = f3rp70_m3mcom_cmd_handle_sys(ops, sub_code, rq,
							dest_slot, rp,
							&res_size);
		break;
	case F3RP70_M3MCOM_MAIN_RTC:
		err_code = f3rp70_m3mcom_cmd_handle_rtc(ops, sub_code, rq,
							rp, &res_size);
		break;
	case F3RP70_M3MCOM_MAIN_IO:
		err_code = f3rp70_m3mcom_cmd_handle_io(ops, sub_code, rq,
						       rq_size, rp, &res_size);
		break;
	case F3RP70_M3MCOM_MAIN_DEV:
		err_code = f3rp70_m3mcom_dev_handle(ops, work, sub_code, rq,
						    rq_size, rp, &res_size);
		break;
	case F3RP70_M3MCOM_MAIN_FORCE:
		if (sub_code == F3RP70_M3MCOM_SUB_FORCE_SET_ADD)
			err_code = f3rp70_m3mcom_dev_handle_setadd(ops, work,
								   rq, rq_size);
		/* 31-02 (SET_DEL) / 31-03 (SET_CLR) succeed as 4.14 no-ops. */
		break;
	default:
		/* Dummy commands: 03-01/03, 08-02, 20-01/02/03 */
		break;
	}

	if (max_res_size < F3RP70_M3MCOM_RES_HDR_BYTES ||
	    res_size > max_res_size - F3RP70_M3MCOM_OFF_ERR_CODE) {
		res_size = F3RP70_M3MCOM_ERR_CODE_BYTES;
		err_code = F3RP70_M3MCOM_MCMD_ERR_BUFSIZE_MAX;
	}
out:
	f3rp70_m3mcom_cmd_put_u16(res + F3RP70_M3MCOM_OFF_DATA_SIZE, res_size);
	f3rp70_m3mcom_cmd_put_u16(res + F3RP70_M3MCOM_OFF_ERR_CODE, err_code);
}
