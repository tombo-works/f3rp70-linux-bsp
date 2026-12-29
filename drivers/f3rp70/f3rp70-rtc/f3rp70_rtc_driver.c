// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2014 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

/*
 * Yokogawa F3RP70 PL RTC bridge with opt-in calendar setting.
 * Register protocol derived from rtc-4574.c.
 */

#include <linux/bcd.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/rtc.h>

#define F3RP70_RTC_CTRL		0x00
#define F3RP70_RTC_CLKP		0x04
#define F3RP70_RTC_STATUS	0x1c
#define F3RP70_RTC_RD_SEC	0x20
#define F3RP70_RTC_RD_YEAR	0x38
#define F3RP70_RTC_WR_SEC	0x40
#define F3RP70_RTC_WR_YEAR	0x58
#define F3RP70_RTC_REG_STRIDE	sizeof(u32)
#define F3RP70_RTC_CTRL_TRSF	BIT(0)
#define F3RP70_RTC_CTRL_RW	BIT(1)
#define F3RP70_RTC_READ		(F3RP70_RTC_CTRL_RW | F3RP70_RTC_CTRL_TRSF)
#define F3RP70_RTC_WRITE	F3RP70_RTC_CTRL_TRSF
#define F3RP70_RTC_END		BIT(31)
#define F3RP70_RTC_FOS		BIT(7)	/* SEC bit7: oscillator stop */
#define F3RP70_RTC_BUSY		BIT(7)	/* MIN..MON bit7: update in progress */
#define F3RP70_RTC_BYTE_MASK	0xffU
/*
 * RTC-4574SA encodes weekday as a 7-bit one-hot bitmask (BIT(0)=Sun ..
 * BIT(6)=Sat) rather than BCD.
 */
#define F3RP70_RTC_WDAY_SAT_BIT	BIT(6)
#define F3RP70_RTC_BCD_NIBBLE	0x0fU
#define F3RP70_RTC_BCD_SHIFT	4U
#define F3RP70_RTC_BCD_MAX	9U
/* PL bridge serial clock divider inherited from legacy rtc-4574.c. */
#define F3RP70_RTC_CLOCK	0x36
#define F3RP70_RTC_TIMEOUT_US	100000
#define F3RP70_RTC_POLL_US	100
#define F3RP70_RTC_BUSY_MIN_US	300
#define F3RP70_RTC_BUSY_MAX_US	500
#define F3RP70_RTC_ATTEMPTS	3
#define F3RP70_RTC_EPOCH_YEAR	70	/* struct rtc_time tm_year for 1970 */
#define F3RP70_RTC_MAX_YEAR	169	/* struct rtc_time tm_year for 2069 */
#define F3RP70_RTC_CENTURY	100
#define F3RP70_RTC_TM_BASE_YEAR	1900
#define F3RP70_RTC_VERIFY_TOL_S	2
#define F3RP70_RTC_RANGE_MAX	3155759999LL	/* 2069-12-31 23:59:59 UTC */

enum f3rp70_rtc_field {
	F3RP70_RTC_FIELD_SEC = 0,
	F3RP70_RTC_FIELD_MIN,
	F3RP70_RTC_FIELD_HOUR,
	F3RP70_RTC_FIELD_WDAY,
	F3RP70_RTC_FIELD_MDAY,
	F3RP70_RTC_FIELD_MON,
	F3RP70_RTC_FIELD_YEAR,
	F3RP70_RTC_REG_COUNT,
};

static bool allow_set_time;
module_param(allow_set_time, bool, 0444);
MODULE_PARM_DESC(allow_set_time, "Enable explicit calendar setting (default off)");

struct f3rp70_rtc {
	void __iomem *base;
	struct rtc_device *rtc;
	int fault; /* Sticky bridge fault; once set, refuse further transactions. */
};

static int f3rp70_rtc_driver_fault(struct f3rp70_rtc *priv, int err)
{
	if (!priv->fault)
		priv->fault = err;
	return err;
}

static void f3rp70_rtc_driver_set_phase(const char **phase, const char *name)
{
	if (phase)
		*phase = name;
}

static int f3rp70_rtc_driver_ready(struct f3rp70_rtc *priv)
{
	if (readl(priv->base + F3RP70_RTC_STATUS) & F3RP70_RTC_END)
		return f3rp70_rtc_driver_fault(priv, -EIO);
	return 0;
}

/*
 * Run one PL-bridge <-> RTC-chip transaction with a dedicated per-transfer
 * timeout: start command, poll END flag within F3RP70_RTC_TIMEOUT_US, and
 * acknowledge/verify END clearance. Giving each transfer its own budget avoids
 * false sticky faults when PREEMPT_RT preempts between write and verify or
 * between FR retries while still bounding a hung hardware transfer to 100 ms.
 */
static int f3rp70_rtc_driver_transfer(struct f3rp70_rtc *priv, u32 command,
				      const char **phase)
{
	u32 status;
	int ret;

	f3rp70_rtc_driver_set_phase(phase, "write");
	writel(command, priv->base + F3RP70_RTC_CTRL);
	/* Read back CTRL to flush the posted MMIO write before polling. */
	readl(priv->base + F3RP70_RTC_CTRL);
	f3rp70_rtc_driver_set_phase(phase, "wait");
	ret = readl_poll_timeout(priv->base + F3RP70_RTC_STATUS, status,
				 status & F3RP70_RTC_END, F3RP70_RTC_POLL_US,
				 F3RP70_RTC_TIMEOUT_US);
	if (ret)
		return f3rp70_rtc_driver_fault(priv, -ETIMEDOUT);

	f3rp70_rtc_driver_set_phase(phase, "ack");
	writel(F3RP70_RTC_END, priv->base + F3RP70_RTC_STATUS);
	if (readl(priv->base + F3RP70_RTC_STATUS) & F3RP70_RTC_END)
		return f3rp70_rtc_driver_fault(priv, -EIO);
	return 0;
}

static bool f3rp70_rtc_driver_bcd_valid(u8 value)
{
	return (value & F3RP70_RTC_BCD_NIBBLE) <= F3RP70_RTC_BCD_MAX &&
	       (value >> F3RP70_RTC_BCD_SHIFT) <= F3RP70_RTC_BCD_MAX;
}

static int f3rp70_rtc_driver_snapshot(struct f3rp70_rtc *priv, u8 *raw)
{
	int ret;
	int i;

	ret = f3rp70_rtc_driver_ready(priv);
	if (ret)
		return ret;
	ret = f3rp70_rtc_driver_transfer(priv, F3RP70_RTC_READ, NULL);
	if (ret)
		return ret;
	for (i = 0; i < F3RP70_RTC_REG_COUNT; i++)
		raw[i] = readl(priv->base + F3RP70_RTC_RD_SEC +
			       i * F3RP70_RTC_REG_STRIDE) & F3RP70_RTC_BYTE_MASK;
	return 0;
}

static int f3rp70_rtc_driver_decode(const u8 *raw, struct rtc_time *tm)
{
	struct rtc_time value = { 0 };
	int i;

	/* WDAY is 7-bit one-hot (BIT(0)=Sun .. BIT(6)=Sat), not BCD. */
	if (!is_power_of_2(raw[F3RP70_RTC_FIELD_WDAY]) ||
	    raw[F3RP70_RTC_FIELD_WDAY] > F3RP70_RTC_WDAY_SAT_BIT)
		return -EINVAL;
	for (i = 0; i < F3RP70_RTC_REG_COUNT; i++) {
		if (i == F3RP70_RTC_FIELD_WDAY)
			continue;
		if (!f3rp70_rtc_driver_bcd_valid(raw[i]))
			return -EINVAL;
	}
	value.tm_sec = bcd2bin(raw[F3RP70_RTC_FIELD_SEC]);
	value.tm_min = bcd2bin(raw[F3RP70_RTC_FIELD_MIN]);
	value.tm_hour = bcd2bin(raw[F3RP70_RTC_FIELD_HOUR]);
	value.tm_wday = __ffs(raw[F3RP70_RTC_FIELD_WDAY]);
	value.tm_mday = bcd2bin(raw[F3RP70_RTC_FIELD_MDAY]);
	value.tm_mon = bcd2bin(raw[F3RP70_RTC_FIELD_MON]) - 1;
	value.tm_year = bcd2bin(raw[F3RP70_RTC_FIELD_YEAR]);
	if (value.tm_year < F3RP70_RTC_EPOCH_YEAR)
		value.tm_year += F3RP70_RTC_CENTURY;
	if (rtc_valid_tm(&value))
		return -EINVAL;
	value.tm_yday = rtc_year_days(value.tm_mday, value.tm_mon,
				      value.tm_year + F3RP70_RTC_TM_BASE_YEAR);
	*tm = value;
	return 0;
}

static int f3rp70_rtc_driver_read(struct f3rp70_rtc *priv, struct rtc_time *tm,
				  const char **reason)
{
	u8 raw[F3RP70_RTC_REG_COUNT];
	int attempt;
	int ret;

	*reason = "";
	if (priv->fault)
		return -EIO;
	for (attempt = 0; attempt < F3RP70_RTC_ATTEMPTS; attempt++) {
		ret = f3rp70_rtc_driver_snapshot(priv, raw);
		if (ret)
			return ret;
		if (raw[F3RP70_RTC_FIELD_SEC] & F3RP70_RTC_FOS) {
			*reason = "; FOS is set; RTC time is unreliable";
			return -EINVAL;
		}
		/*
		 * SEC bit7 is FOS and YEAR bit7 is used by BCD years 80..99,
		 * so only MIN..MON carry the RTC-4574SA update-in-progress bit.
		 */
		if ((raw[F3RP70_RTC_FIELD_MIN] | raw[F3RP70_RTC_FIELD_HOUR] |
		     raw[F3RP70_RTC_FIELD_WDAY] | raw[F3RP70_RTC_FIELD_MDAY] |
		     raw[F3RP70_RTC_FIELD_MON]) & F3RP70_RTC_BUSY) {
			if (attempt + 1 < F3RP70_RTC_ATTEMPTS)
				usleep_range(F3RP70_RTC_BUSY_MIN_US,
					     F3RP70_RTC_BUSY_MAX_US);
			continue;
		}
		ret = f3rp70_rtc_driver_decode(raw, tm);
		if (ret == -EINVAL)
			*reason = "; invalid calendar data";
		return ret;
	}
	return -EAGAIN;
}

static int f3rp70_rtc_driver_read_time(struct device *dev, struct rtc_time *tm)
{
	struct f3rp70_rtc *priv = dev_get_drvdata(dev);
	const char *reason;
	int ret;

	ret = f3rp70_rtc_driver_read(priv, tm, &reason);
	if (ret)
		dev_err_ratelimited(dev,
				    "RTC read failed: %d (bridge fault %d)%s\n",
				    ret, priv->fault, reason);
	return ret;
}

static const struct rtc_class_ops f3rp70_rtc_ops = {
	.read_time = f3rp70_rtc_driver_read_time,
};

static int f3rp70_rtc_driver_encode(struct rtc_time *tm, u8 *raw,
				    time64_t *seconds)
{
	struct rtc_time value;

	if (tm->tm_year < F3RP70_RTC_EPOCH_YEAR ||
	    tm->tm_year > F3RP70_RTC_MAX_YEAR || rtc_valid_tm(tm))
		return -EINVAL;
	*seconds = rtc_tm_to_time64(tm);
	rtc_time64_to_tm(*seconds, &value);
	raw[F3RP70_RTC_FIELD_SEC] = bin2bcd(value.tm_sec);
	raw[F3RP70_RTC_FIELD_MIN] = bin2bcd(value.tm_min);
	raw[F3RP70_RTC_FIELD_HOUR] = bin2bcd(value.tm_hour);
	/* RTC-4574SA weekday register uses one-hot BIT(0..6) for Sun..Sat. */
	raw[F3RP70_RTC_FIELD_WDAY] = BIT(value.tm_wday);
	raw[F3RP70_RTC_FIELD_MDAY] = bin2bcd(value.tm_mday);
	raw[F3RP70_RTC_FIELD_MON] = bin2bcd(value.tm_mon + 1);
	raw[F3RP70_RTC_FIELD_YEAR] = bin2bcd(value.tm_year % F3RP70_RTC_CENTURY);
	return 0;
}

static int f3rp70_rtc_driver_verify(struct device *dev, time64_t expected)
{
	struct f3rp70_rtc *priv = dev_get_drvdata(dev);
	struct rtc_time actual;
	struct rtc_time canonical;
	const char *reason;
	time64_t seconds;
	int ret;

	ret = f3rp70_rtc_driver_read(priv, &actual, &reason);
	if (ret) {
		dev_err_ratelimited(dev, "RTC set readback failed: %d%s\n",
				    ret, reason);
		return ret == -EINVAL ? -EIO : ret;
	}
	seconds = rtc_tm_to_time64(&actual);
	rtc_time64_to_tm(seconds, &canonical);
	if (seconds < expected ||
	    seconds - expected > F3RP70_RTC_VERIFY_TOL_S ||
	    actual.tm_wday != canonical.tm_wday)
		return -EIO;
	return 0;
}

static int f3rp70_rtc_driver_set_time(struct device *dev, struct rtc_time *tm)
{
	struct f3rp70_rtc *priv = dev_get_drvdata(dev);
	const char *phase = "prepare";
	struct rtc_time value = *tm;
	time64_t seconds;
	u8 raw[F3RP70_RTC_REG_COUNT];
	int ret;
	int i;

	ret = f3rp70_rtc_driver_encode(&value, raw, &seconds);
	if (ret)
		goto out;
	if (priv->fault) {
		ret = -EIO;
		goto out;
	}
	ret = f3rp70_rtc_driver_ready(priv);
	if (ret)
		goto out;
	for (i = 0; i < F3RP70_RTC_REG_COUNT; i++)
		writel(raw[i], priv->base + F3RP70_RTC_WR_SEC +
		       i * F3RP70_RTC_REG_STRIDE);
	/*
	 * Once a write transfer starts, any transfer or readback failure leaves
	 * the RTC chip state uncertain; latch a sticky bridge fault.
	 */
	ret = f3rp70_rtc_driver_transfer(priv, F3RP70_RTC_WRITE, &phase);
	if (!ret) {
		phase = "verify";
		ret = f3rp70_rtc_driver_verify(dev, seconds);
	}
	if (ret)
		f3rp70_rtc_driver_fault(priv, ret);
out:
	if (ret)
		dev_err_ratelimited(dev,
				    "RTC set failed: %d (%s, bridge fault %d)\n",
				    ret, phase, priv->fault);
	return ret;
}

static const struct rtc_class_ops f3rp70_rtc_write_ops = {
	.read_time = f3rp70_rtc_driver_read_time,
	.set_time = f3rp70_rtc_driver_set_time,
};

static int f3rp70_rtc_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct resource *res;
	struct f3rp70_rtc *priv;
	struct rtc_time tm;
	const char *reason;
	bool initial_invalid;
	int ret;

	if (IS_ENABLED(CONFIG_RTC_INTF_DEV_UIE_EMUL))
		return dev_err_probe(dev, -EINVAL,
				     "UIE emulation is unsupported\n");
	if (device_property_present(dev, "start-year"))
		return dev_err_probe(dev, -EINVAL,
				     "start-year would change legacy year interpretation\n");
	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res || resource_size(res) < F3RP70_RTC_WR_YEAR + sizeof(u32))
		return dev_err_probe(dev, -EINVAL, "missing or short RTC resource\n");
	priv->base = devm_ioremap_resource(dev, res);
	if (IS_ERR(priv->base))
		return dev_err_probe(dev, PTR_ERR(priv->base), "cannot map RTC bridge\n");
	platform_set_drvdata(pdev, priv);

	/* Configure the PL bridge serial clock divider before any transfer. */
	writel(F3RP70_RTC_CLOCK, priv->base + F3RP70_RTC_CLKP);
	if (readl(priv->base + F3RP70_RTC_CLKP) != F3RP70_RTC_CLOCK)
		return dev_err_probe(dev, -EIO, "RTC clock readback mismatch\n");

	/* Probe bridge health before publishing /dev/rtc0; keep invalid time registerable. */
	ret = f3rp70_rtc_driver_read(priv, &tm, &reason);
	if (ret && ret != -EINVAL)
		return dev_err_probe(dev, ret,
				     "initial RTC read failed (bridge fault %d)%s\n",
				     priv->fault, reason);
	initial_invalid = (ret == -EINVAL);

	priv->rtc = devm_rtc_allocate_device(dev);
	if (IS_ERR(priv->rtc))
		return dev_err_probe(dev, PTR_ERR(priv->rtc), "cannot allocate RTC\n");
	priv->rtc->ops = allow_set_time ? &f3rp70_rtc_write_ops : &f3rp70_rtc_ops;
	priv->rtc->range_min = 0;
	priv->rtc->range_max = F3RP70_RTC_RANGE_MAX;
	clear_bit(RTC_FEATURE_ALARM, priv->rtc->features);
	clear_bit(RTC_FEATURE_UPDATE_INTERRUPT, priv->rtc->features);
	ret = devm_rtc_register_device(priv->rtc);
	if (ret)
		return dev_err_probe(dev, ret, "cannot register RTC\n");
	if (test_bit(RTC_NO_CDEV, &priv->rtc->flags))
		return dev_err_probe(dev, -ENODEV, "RTC character device unavailable\n");
	if (initial_invalid)
		dev_warn(dev, "RTC time invalid; set UTC time via RTC_SET_TIME; verify progression\n");
	return 0;
}

static const struct of_device_id f3rp70_rtc_of_match[] = {
	{ .compatible = "ykgw,rtc-ctrl-1.0" },
	{ }
};
MODULE_DEVICE_TABLE(of, f3rp70_rtc_of_match);

static struct platform_driver f3rp70_rtc_driver = {
	.probe = f3rp70_rtc_driver_probe,
	.driver = {
		.name = "f3rp70-rtc",
		.of_match_table = f3rp70_rtc_of_match,
	},
};
module_platform_driver(f3rp70_rtc_driver);

MODULE_DESCRIPTION("F3RP70 PL RTC bridge with opt-in calendar setting");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
