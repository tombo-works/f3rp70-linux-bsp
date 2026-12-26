// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/build_bug.h>
#include <linux/errno.h>
#include <linux/printk.h>
#include <linux/rtc.h>
#include <linux/string.h>
#include <linux/time.h>
#include <linux/time64.h>
#include <linux/timekeeping.h>

#include "f3rp70_m3mcom_internal.h"

static_assert(F3RP70_M3MCOM_FRAME_MAX == F3RP70_BUS_CPU_CCA_BUF_SIZE);
static_assert(F3RP70_M3MCOM_SYS_ID_BYTES == F3RP70_BUS_SYS_ID_BYTES);
static_assert(F3RP70_M3MCOM_SYS_REV_BYTES == F3RP70_BUS_SYS_REV_BYTES);
static_assert(F3RP70_M3MCOM_ALM_WORDS == F3RP70_BUS_CPU_ALM_FACTOR_WORDS);
static_assert(F3RP70_M3MCOM_UNITS == F3RP70_BUS_UNITS);
static_assert(F3RP70_M3MCOM_SLOTS == F3RP70_BUS_SLOTS);
static_assert(F3RP70_M3MCOM_CPU_SLOTS == F3RP70_BUS_CPU_SLOTS);
static_assert(F3RP70_M3MCOM_IO_ERR_NO_MODULE == -F3RP70_M3IO_ERR_NO_MODULE);
static_assert(F3RP70_M3MCOM_IO_ERR_BAD_PARAM == -F3RP70_M3IO_ERR_BAD_PARAM);

#ifdef CONFIG_RTC_HCTOSYS_DEVICE
#define F3RP70_M3MCOM_RTC_DEVICE	CONFIG_RTC_HCTOSYS_DEVICE
#else
#define F3RP70_M3MCOM_RTC_DEVICE	"rtc0"
#endif

/*
 * All ops callbacks run exclusively on mcmdsrvThread, so Level 1/2 handle
 * acquisition and -ENODEV stale-handle retry require no extra locking.
 * When a cached handle fails with -ENODEV (after provider rebind), release it,
 * reacquire via get_active(), and retry once so the first M-command succeeds.
 */
static int f3rp70_m3mcom_ops_ensure_bus(struct f3rp70_m3mcom *srv, bool *cached)
{
	*cached = !!srv->bus;
	return *cached ? 0 : f3rp70_bus_get_active(&srv->bus);
}

static bool f3rp70_m3mcom_ops_retry_bus(struct f3rp70_m3mcom *srv, int ret,
					bool *cached)
{
	if (ret != -ENODEV)
		return false;
	f3rp70_bus_put(srv->bus);
	srv->bus = NULL;
	srv->table_dirty = true;
	if (*cached) {
		*cached = false;
		if (f3rp70_bus_get_active(&srv->bus) == 0)
			return true;
	}
	mutex_lock(&srv->lock);
	srv->tbl_num = 0;
	mutex_unlock(&srv->lock);
	return false;
}

static int f3rp70_m3mcom_ops_ensure_m3cpu(struct f3rp70_m3mcom *srv,
					  bool *cached)
{
	*cached = !!srv->m3cpu;
	return *cached ? 0 : f3rp70_m3cpu_get_active(&srv->m3cpu);
}

static bool f3rp70_m3mcom_ops_retry_m3cpu(struct f3rp70_m3mcom *srv, int ret,
					  bool *cached)
{
	if (ret != -ENODEV)
		return false;
	f3rp70_m3cpu_put(srv->m3cpu);
	srv->m3cpu = NULL;
	if (!*cached)
		return false;
	*cached = false;
	return f3rp70_m3cpu_get_active(&srv->m3cpu) == 0;
}

static int f3rp70_m3mcom_ops_ensure_m3dev(struct f3rp70_m3mcom *srv,
					  bool *cached)
{
	*cached = !!srv->m3dev;
	return *cached ? 0 : f3rp70_m3dev_get_active(&srv->m3dev);
}

static bool f3rp70_m3mcom_ops_retry_m3dev(struct f3rp70_m3mcom *srv, int ret,
					  bool *cached)
{
	if (ret != -ENODEV)
		return false;
	f3rp70_m3dev_put(srv->m3dev);
	srv->m3dev = NULL;
	if (!*cached)
		return false;
	*cached = false;
	return f3rp70_m3dev_get_active(&srv->m3dev) == 0;
}

static int f3rp70_m3mcom_ops_ensure_m3io(struct f3rp70_m3mcom *srv,
					 bool *cached)
{
	*cached = !!srv->m3io;
	return *cached ? 0 : f3rp70_m3io_get_active(&srv->m3io);
}

static bool f3rp70_m3mcom_ops_retry_m3io(struct f3rp70_m3mcom *srv, int ret,
					 bool *cached)
{
	if (ret != -ENODEV)
		return false;
	f3rp70_m3io_put(srv->m3io);
	srv->m3io = NULL;
	if (!*cached)
		return false;
	*cached = false;
	return f3rp70_m3io_get_active(&srv->m3io) == 0;
}

static int f3rp70_m3mcom_ops_get_system(void *ctx,
					struct f3rp70_m3mcom_sys_info *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	struct f3rp70_bus_system sys;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_bus(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_bus_get_system(srv->bus, &sys);
	} while (f3rp70_m3mcom_ops_retry_bus(srv, ret, &cached));
	if (ret)
		return ret;
	memcpy(out->sys_id, sys.sys_id, sizeof(out->sys_id));
	memcpy(out->sys_rev, sys.sys_rev, sizeof(out->sys_rev));
	return 0;
}

static int f3rp70_m3mcom_ops_read_module(void *ctx, unsigned int unit,
					 unsigned int slot,
					 struct f3rp70_m3mcom_mod_info *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	struct f3rp70_bus_module_info mod;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_bus(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_bus_read_modules(srv->bus, unit, slot, 1, &mod);
	} while (f3rp70_m3mcom_ops_retry_bus(srv, ret, &cached));
	if (ret)
		return ret;
	out->name = mod.name;
	out->type = mod.type;
	out->subtype = mod.subtype;
	out->input_bytes = mod.input_bytes;
	out->output_bytes = mod.output_bytes;
	return 0;
}

static int f3rp70_m3mcom_ops_read_factors(void *ctx, u16 *err, u16 *alm)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_bus(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_bus_cpu_read_factors(srv->bus, err, alm);
	} while (f3rp70_m3mcom_ops_retry_bus(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_read_rtc(void *ctx,
				      struct f3rp70_m3mcom_rtc_time *out)
{
	struct timespec64 ts;
	struct tm tm;
	int tz_min = READ_ONCE(sys_tz.tz_minuteswest);
	int year;

	(void)ctx;
	ktime_get_real_ts64(&ts);
	time64_to_tm(ts.tv_sec, -tz_min * F3RP70_M3MCOM_SECS_PER_MIN, &tm);
	year = (int)(tm.tm_year + F3RP70_M3MCOM_TM_BASE_YEAR -
		     F3RP70_M3MCOM_RTC_BASE_YEAR);
	if (year < 0)
		year = 0;
	else if (year >= F3RP70_M3MCOM_RTC_YEAR_MOD)
		year %= F3RP70_M3MCOM_RTC_YEAR_MOD;
	out->year = year;
	out->month = tm.tm_mon + 1;
	out->day = tm.tm_mday;
	out->week = tm.tm_wday;
	out->hour = tm.tm_hour;
	out->minute = tm.tm_min;
	out->second = tm.tm_sec;
	return 0;
}

/*
 * Update system time first and then best-effort sync hardware RTC.
 * f3rp70-rtc defaults to allow_set_time=0 (read-only), so rtc_set_time()
 * failures emit a rate-limited warning without failing the M-command (4.14
 * compatibility), while do_settimeofday64() failures propagate to the caller.
 */
static int f3rp70_m3mcom_ops_write_rtc(void *ctx,
				       const struct f3rp70_m3mcom_rtc_time *in,
				       bool set_date, bool set_time)
{
	struct timespec64 ts;
	struct tm local_tm, utc_tm;
	struct rtc_time rtc_tm;
	struct rtc_device *rtc;
	int tz_min = READ_ONCE(sys_tz.tz_minuteswest);
	int ret, rtc_ret;

	(void)ctx;
	if (!set_date && !set_time)
		return 0;

	ktime_get_real_ts64(&ts);
	time64_to_tm(ts.tv_sec, -tz_min * F3RP70_M3MCOM_SECS_PER_MIN,
		     &local_tm);
	if (set_date) {
		local_tm.tm_year = in->year + F3RP70_M3MCOM_RTC_BASE_YEAR -
				   F3RP70_M3MCOM_TM_BASE_YEAR;
		local_tm.tm_mon = in->month - 1;
		local_tm.tm_mday = in->day;
	}
	if (set_time) {
		local_tm.tm_hour = in->hour;
		local_tm.tm_min = in->minute;
		local_tm.tm_sec = in->second;
	}

	ts.tv_sec = mktime64((unsigned int)(local_tm.tm_year +
					    F3RP70_M3MCOM_TM_BASE_YEAR),
			     (unsigned int)(local_tm.tm_mon + 1),
			     (unsigned int)local_tm.tm_mday,
			     (unsigned int)local_tm.tm_hour,
			     (unsigned int)local_tm.tm_min,
			     (unsigned int)local_tm.tm_sec);
	ts.tv_sec += (time64_t)tz_min * F3RP70_M3MCOM_SECS_PER_MIN;
	/* Match 4.14 half-second centering to reduce 1-second RTC quantization skew. */
	ts.tv_nsec = NSEC_PER_SEC >> 1;

	ret = do_settimeofday64(&ts);
	if (ret)
		return ret;

	time64_to_tm(ts.tv_sec, 0, &utc_tm);
	memset(&rtc_tm, 0, sizeof(rtc_tm));
	rtc_tm.tm_year = (int)utc_tm.tm_year;
	rtc_tm.tm_mon = utc_tm.tm_mon;
	rtc_tm.tm_mday = utc_tm.tm_mday;
	rtc_tm.tm_hour = utc_tm.tm_hour;
	rtc_tm.tm_min = utc_tm.tm_min;
	rtc_tm.tm_sec = utc_tm.tm_sec;
	rtc_tm.tm_wday = utc_tm.tm_wday;
	rtc_tm.tm_yday = utc_tm.tm_yday;

	rtc = rtc_class_open(F3RP70_M3MCOM_RTC_DEVICE);
	if (rtc) {
		rtc_ret = rtc_set_time(rtc, &rtc_tm);
		if (rtc_ret)
			pr_warn_ratelimited("f3rp70-m3mcom: %s set_time failed: %d\n",
					    F3RP70_M3MCOM_RTC_DEVICE, rtc_ret);
		rtc_class_close(rtc);
	}
	return 0;
}

static int f3rp70_m3mcom_ops_read_io_reg(void *ctx, unsigned int unit,
					 unsigned int slot, unsigned int width,
					 unsigned int first, unsigned int count,
					 void *buf)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3io(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3io_read_register(srv->m3io, unit, slot, width,
						first, count, buf);
	} while (f3rp70_m3mcom_ops_retry_m3io(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_write_io_reg(void *ctx, unsigned int unit,
					  unsigned int slot, unsigned int width,
					  unsigned int first, unsigned int count,
					  const void *buf)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3io(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3io_write_register(srv->m3io, unit, slot, width,
						 first, count, buf);
	} while (f3rp70_m3mcom_ops_retry_m3io(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_read_io_input(void *ctx, unsigned int unit,
					   unsigned int slot,
					   unsigned int first_word,
					   unsigned int words, u16 *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3io(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3io_read_input_words(srv->m3io, unit, slot,
						   first_word, words, out);
	} while (f3rp70_m3mcom_ops_retry_m3io(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_read_io_output(void *ctx, unsigned int unit,
					    unsigned int slot,
					    unsigned int first_word,
					    unsigned int words, u16 *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3io(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3io_read_output_words(srv->m3io, unit, slot,
						    first_word, words, out);
	} while (f3rp70_m3mcom_ops_retry_m3io(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_write_io_output(void *ctx, unsigned int unit,
					     unsigned int slot,
					     unsigned int first_word,
					     unsigned int words,
					     const u16 *data, const u16 *mask)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3io(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3io_write_output_words(srv->m3io, unit, slot,
						     first_word, words,
						     data, mask);
	} while (f3rp70_m3mcom_ops_retry_m3io(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_read_dev_words(void *ctx,
					    enum f3rp70_m3mcom_dev_space space,
					    bool is_reg, s32 no, s32 num,
					    u16 *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3dev(srv, &cached);
	if (ret)
		return ret;
	do {
		if (space == F3RP70_M3MCOM_SPACE_INTERNAL) {
			ret = is_reg ? f3rp70_m3dev_read_internal_reg(srv->m3dev,
								      no, num,
								      out) :
				       f3rp70_m3dev_read_internal_relay(srv->m3dev,
									no, num,
									out);
		} else if (space == F3RP70_M3MCOM_SPACE_COM) {
			ret = is_reg ? f3rp70_m3dev_read_com_reg(srv->m3dev,
								 no, num, out) :
				       f3rp70_m3dev_read_com_relay(srv->m3dev,
								   no, num,
								   out);
		} else {
			ret = is_reg ? f3rp70_m3dev_read_link_reg(srv->m3dev,
								  no, num,
								  out) :
				       f3rp70_m3dev_read_link_relay(srv->m3dev,
								    no, num,
								    out);
		}
	} while (f3rp70_m3mcom_ops_retry_m3dev(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_write_dev_words(void *ctx,
					     enum f3rp70_m3mcom_dev_space space,
					     bool is_reg, s32 no, s32 num,
					     const u16 *in)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3dev(srv, &cached);
	if (ret)
		return ret;
	do {
		if (space == F3RP70_M3MCOM_SPACE_INTERNAL) {
			ret = is_reg ? f3rp70_m3dev_write_internal_reg(srv->m3dev,
								       no, num,
								       in) :
				       f3rp70_m3dev_write_internal_relay(srv->m3dev,
									 no, num,
									 in);
		} else if (space == F3RP70_M3MCOM_SPACE_COM) {
			ret = is_reg ? f3rp70_m3dev_write_com_reg(srv->m3dev,
								  no, num, in) :
				       f3rp70_m3dev_write_com_relay(srv->m3dev,
								    no, num,
								    in);
		} else {
			ret = is_reg ? f3rp70_m3dev_write_link_reg(srv->m3dev,
								   no, num,
								   in) :
				       f3rp70_m3dev_write_link_relay(srv->m3dev,
								     no, num,
								     in);
		}
	} while (f3rp70_m3mcom_ops_retry_m3dev(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_read_dev_bits(void *ctx,
					   enum f3rp70_m3mcom_dev_space space,
					   s32 no, s32 num, u8 *out)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3dev(srv, &cached);
	if (ret)
		return ret;
	do {
		if (space == F3RP70_M3MCOM_SPACE_INTERNAL)
			ret = f3rp70_m3dev_read_internal_relay_b(srv->m3dev,
								 no, num, out);
		else if (space == F3RP70_M3MCOM_SPACE_COM)
			ret = f3rp70_m3dev_read_com_relay_b(srv->m3dev,
							    no, num, out);
		else
			ret = f3rp70_m3dev_read_link_relay_b(srv->m3dev,
							     no, num, out);
	} while (f3rp70_m3mcom_ops_retry_m3dev(srv, ret, &cached));
	return ret;
}

static int f3rp70_m3mcom_ops_write_dev_bits(void *ctx,
					    enum f3rp70_m3mcom_dev_space space,
					    s32 no, s32 num, const u8 *in)
{
	struct f3rp70_m3mcom *srv = ctx;
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3dev(srv, &cached);
	if (ret)
		return ret;
	do {
		if (space == F3RP70_M3MCOM_SPACE_INTERNAL)
			ret = f3rp70_m3dev_write_internal_relay_b(srv->m3dev,
								  no, num, in);
		else if (space == F3RP70_M3MCOM_SPACE_COM)
			ret = f3rp70_m3dev_write_com_relay_b(srv->m3dev,
							     no, num, in);
		else
			ret = f3rp70_m3dev_write_link_relay_b(srv->m3dev,
							      no, num, in);
	} while (f3rp70_m3mcom_ops_retry_m3dev(srv, ret, &cached));
	return ret;
}

int __f3rp70_m3mcom_ops_send_mcom_event(struct f3rp70_m3mcom *srv,
					unsigned int slot, u16 req_id)
{
	bool cached;
	int ret;

	ret = f3rp70_m3mcom_ops_ensure_m3cpu(srv, &cached);
	if (ret)
		return ret;
	do {
		ret = f3rp70_m3cpu_send_mcom_event(srv->m3cpu, slot, req_id);
	} while (f3rp70_m3mcom_ops_retry_m3cpu(srv, ret, &cached));
	return ret;
}

void __f3rp70_m3mcom_ops_init(struct f3rp70_m3mcom *srv)
{
	srv->ops = (struct f3rp70_m3mcom_ops) {
		.context = srv,
		.get_system = f3rp70_m3mcom_ops_get_system,
		.read_module = f3rp70_m3mcom_ops_read_module,
		.read_factors = f3rp70_m3mcom_ops_read_factors,
		.read_rtc = f3rp70_m3mcom_ops_read_rtc,
		.write_rtc = f3rp70_m3mcom_ops_write_rtc,
		.read_io_reg = f3rp70_m3mcom_ops_read_io_reg,
		.write_io_reg = f3rp70_m3mcom_ops_write_io_reg,
		.read_io_input = f3rp70_m3mcom_ops_read_io_input,
		.read_io_output = f3rp70_m3mcom_ops_read_io_output,
		.write_io_output = f3rp70_m3mcom_ops_write_io_output,
		.read_dev_words = f3rp70_m3mcom_ops_read_dev_words,
		.write_dev_words = f3rp70_m3mcom_ops_write_dev_words,
		.read_dev_bits = f3rp70_m3mcom_ops_read_dev_bits,
		.write_dev_bits = f3rp70_m3mcom_ops_write_dev_bits,
	};
}

void __f3rp70_m3mcom_ops_release(struct f3rp70_m3mcom *srv)
{
	if (srv->m3io) {
		f3rp70_m3io_put(srv->m3io);
		srv->m3io = NULL;
	}
	if (srv->m3dev) {
		f3rp70_m3dev_put(srv->m3dev);
		srv->m3dev = NULL;
	}
	if (srv->m3cpu) {
		f3rp70_m3cpu_put(srv->m3cpu);
		srv->m3cpu = NULL;
	}
	if (srv->bus) {
		f3rp70_bus_put(srv->bus);
		srv->bus = NULL;
	}
}
