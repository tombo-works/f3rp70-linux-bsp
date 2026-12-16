// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

/* System register ownership extracted from the F3RP70 system control driver. */

#include <linux/bitops.h>
#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/io.h>
#include <linux/kref.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>

#include "f3rp70_syshw_internal.h"

#define F3RP70_SYSHW_BIC_LED_ON		0x80U
#define F3RP70_SYSHW_BIC_LED_OFF	0x00U
#define F3RP70_SYSHW_SD_LED_ON		1U
#define F3RP70_SYSHW_SD_LED_OFF		0U
/*
 * PL LED control register bits (legacy 4.14 f3rp7x_sysctl.c):
 *   LED_CTL_OUT_EN (BIT(0)): enables LED output drivers.
 *   LED_CTL_MODE   (BIT(1)): selects software-driven LED control mode.
 * LED_DAT_BAT (BIT(7)) is an active-high battery-OK / low-voltage status input
 * exported as raw bit state to match 4.14 M3SC_GET_BAT_STATUS.
 */
#define F3RP70_SYSHW_LED_CTL_MODE	BIT(1)
#define F3RP70_SYSHW_LED_CTL_OUT_EN	BIT(0)
#define F3RP70_SYSHW_LED_DAT_BAT	BIT(7)
#define F3RP70_SYSHW_LED_DAT_U1		BIT(8)
#define F3RP70_SYSHW_LED_DAT_U2		BIT(9)
#define F3RP70_SYSHW_LED_DAT_U3		BIT(10)
#define F3RP70_SYSHW_LED_DAT_OS		BIT(11)
#define F3RP70_SYSHW_REG_LED_CTL	0x00U
#define F3RP70_SYSHW_REG_LED_DAT	0x04U
#define F3RP70_SYSHW_REG_LED_SD1	0x08U
#define F3RP70_SYSHW_REG_LED_SD2	0x0cU
/*
 * BIC 16-bit big-endian byte lanes swap adjacent pairs ($228/$229/$22a):
 * ALM is at 0x00, RUN at 0x01, and ERR at 0x03 (offset ^ 1 from raw layout).
 */
#define F3RP70_SYSHW_REG_BIC_RUN	0x01U
#define F3RP70_SYSHW_REG_BIC_ALM	0x00U
#define F3RP70_SYSHW_REG_BIC_ERR	0x03U
#define F3RP70_SYSHW_LED_MASK		(BIT(F3RP70_SYSHW_LED_COUNT) - 1)

struct f3rp70_syshw_led_map {
	enum f3rp70_syshw_led_id id;
	u32 reg_or_bit;
};

static const struct f3rp70_syshw_led_map f3rp70_syshw_bic_leds[] = {
	{ F3RP70_SYSHW_LED_RUN, F3RP70_SYSHW_REG_BIC_RUN },
	{ F3RP70_SYSHW_LED_ALM, F3RP70_SYSHW_REG_BIC_ALM },
	{ F3RP70_SYSHW_LED_ERR, F3RP70_SYSHW_REG_BIC_ERR },
};

static const struct f3rp70_syshw_led_map f3rp70_syshw_dat_leds[] = {
	{ F3RP70_SYSHW_LED_U1, F3RP70_SYSHW_LED_DAT_U1 },
	{ F3RP70_SYSHW_LED_U2, F3RP70_SYSHW_LED_DAT_U2 },
	{ F3RP70_SYSHW_LED_U3, F3RP70_SYSHW_LED_DAT_U3 },
	{ F3RP70_SYSHW_LED_OS, F3RP70_SYSHW_LED_DAT_OS },
};

static const struct f3rp70_syshw_led_map f3rp70_syshw_sd_leds[] = {
	{ F3RP70_SYSHW_LED_SD1, F3RP70_SYSHW_REG_LED_SD1 },
	{ F3RP70_SYSHW_LED_SD2, F3RP70_SYSHW_REG_LED_SD2 },
};

/* Do not take the parent device_lock from its synchronously probed child. */
static DEFINE_MUTEX(f3rp70_syshw_registry_lock);
static struct f3rp70_syshw *f3rp70_syshw_registered;

static void f3rp70_syshw_release(struct kref *ref)
{
	struct f3rp70_syshw *syshw = container_of(ref, struct f3rp70_syshw, ref);

	put_device(syshw->dev);
	mutex_destroy(&syshw->lock);
	kfree(syshw);
}

int f3rp70_syshw_get(struct device *supplier, struct f3rp70_syshw **syshw)
{
	int error = -EPROBE_DEFER;

	if (!supplier || !syshw)
		return -EINVAL;
	*syshw = NULL;
	mutex_lock(&f3rp70_syshw_registry_lock);
	if (f3rp70_syshw_registered && f3rp70_syshw_registered->dev == supplier) {
		if (!try_module_get(THIS_MODULE)) {
			error = -ENODEV;
		} else {
			*syshw = f3rp70_syshw_registered;
			kref_get(&(*syshw)->ref);
			error = 0;
		}
	}
	mutex_unlock(&f3rp70_syshw_registry_lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_get);

void f3rp70_syshw_put(struct f3rp70_syshw *syshw)
{
	if (!syshw)
		return;
	kref_put(&syshw->ref, f3rp70_syshw_release);
	module_put(THIS_MODULE);
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_put);

void __f3rp70_syshw_put_internal(struct f3rp70_syshw *syshw)
{
	if (syshw)
		kref_put(&syshw->ref, f3rp70_syshw_release);
}

static u32 f3rp70_syshw_read_leds_locked(struct f3rp70_syshw *syshw)
{
	u32 data = readl(syshw->reg_led + F3RP70_SYSHW_REG_LED_DAT);
	u32 values = 0;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_bic_leds); i++) {
		if (readb(syshw->reg_bic + f3rp70_syshw_bic_leds[i].reg_or_bit) &
		    F3RP70_SYSHW_BIC_LED_ON)
			values |= BIT(f3rp70_syshw_bic_leds[i].id);
	}
	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_dat_leds); i++) {
		if (data & f3rp70_syshw_dat_leds[i].reg_or_bit)
			values |= BIT(f3rp70_syshw_dat_leds[i].id);
	}
	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_sd_leds); i++) {
		if (readl(syshw->reg_led + f3rp70_syshw_sd_leds[i].reg_or_bit))
			values |= BIT(f3rp70_syshw_sd_leds[i].id);
	}
	return values;
}

static void f3rp70_syshw_update_leds_locked(struct f3rp70_syshw *syshw,
					    u32 mask, u32 values)
{
	u32 dat_mask = 0, dat_val = 0;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_bic_leds); i++) {
		u32 bit = BIT(f3rp70_syshw_bic_leds[i].id);

		if (mask & bit)
			writeb(values & bit ? F3RP70_SYSHW_BIC_LED_ON :
					      F3RP70_SYSHW_BIC_LED_OFF,
			       syshw->reg_bic +
			       f3rp70_syshw_bic_leds[i].reg_or_bit);
	}
	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_dat_leds); i++) {
		u32 bit = BIT(f3rp70_syshw_dat_leds[i].id);

		if (mask & bit) {
			dat_mask |= f3rp70_syshw_dat_leds[i].reg_or_bit;
			if (values & bit)
				dat_val |= f3rp70_syshw_dat_leds[i].reg_or_bit;
		}
	}
	if (dat_mask) {
		u32 data = readl(syshw->reg_led + F3RP70_SYSHW_REG_LED_DAT);

		data = (data & ~dat_mask) | dat_val;
		writel(data, syshw->reg_led + F3RP70_SYSHW_REG_LED_DAT);
	}
	for (i = 0; i < ARRAY_SIZE(f3rp70_syshw_sd_leds); i++) {
		u32 bit = BIT(f3rp70_syshw_sd_leds[i].id);

		if (mask & bit)
			writel(values & bit ? F3RP70_SYSHW_SD_LED_ON :
					      F3RP70_SYSHW_SD_LED_OFF,
			       syshw->reg_led +
			       f3rp70_syshw_sd_leds[i].reg_or_bit);
	}
}

int f3rp70_syshw_read_leds(struct f3rp70_syshw *syshw, u32 *values)
{
	int error = 0;

	if (!syshw || !values)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live)
		error = -ENODEV;
	else
		*values = f3rp70_syshw_read_leds_locked(syshw);
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_read_leds);

int f3rp70_syshw_update_leds(struct f3rp70_syshw *syshw, u32 mask, u32 values)
{
	int error = 0;

	if (!syshw)
		return -EINVAL;
	if ((mask | values) & ~F3RP70_SYSHW_LED_MASK || values & ~mask)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live)
		error = -ENODEV;
	else
		f3rp70_syshw_update_leds_locked(syshw, mask, values);
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_update_leds);

int f3rp70_syshw_read_mode(struct f3rp70_syshw *syshw, u32 *value)
{
	unsigned int i;
	int error = 0, bit;
	u32 data = 0;

	if (!syshw || !value)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live) {
		error = -ENODEV;
		goto out;
	}
	/*
	 * Legacy 4.14 inverted raw active-low GPIOs in software; in 6.12
	 * DT rotsw-gpios specifies GPIO_ACTIVE_LOW, so gpiod returns logical 1
	 * directly when a rotary switch bit is asserted.
	 */
	for (i = 0; i < ARRAY_SIZE(syshw->rotsw); i++) {
		bit = gpiod_get_value_cansleep(syshw->rotsw[i]);
		if (bit < 0) {
			error = bit;
			goto out;
		}
		if (bit)
			data |= BIT(i);
	}
	*value = data;
out:
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_read_mode);

int f3rp70_syshw_read_battery(struct f3rp70_syshw *syshw, u32 *value)
{
	int error = 0;

	if (!syshw || !value)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live)
		error = -ENODEV;
	else
		*value = !!(readl(syshw->reg_led + F3RP70_SYSHW_REG_LED_DAT) &
			    F3RP70_SYSHW_LED_DAT_BAT);
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_read_battery);

int f3rp70_syshw_read_brm(struct f3rp70_syshw *syshw,
			  u32 values[F3RP70_SYSHW_BRM_WORDS])
{
	unsigned int i;
	int error = 0;

	if (!syshw || !values)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live)
		error = -ENODEV;
	else if (!syshw->reg_brm)
		error = -EOPNOTSUPP;
	else
		for (i = 0; i < F3RP70_SYSHW_BRM_WORDS; i++)
			values[i] = readl(syshw->reg_brm + i * sizeof(u32));
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_read_brm);

int f3rp70_syshw_get_brm_phys_base(struct f3rp70_syshw *syshw, u64 *phys_base)
{
	int error = 0;

	if (!syshw || !phys_base)
		return -EINVAL;
	mutex_lock(&syshw->lock);
	if (!syshw->live)
		error = -ENODEV;
	else if (!syshw->reg_brm)
		error = -EOPNOTSUPP;
	else
		*phys_base = syshw->brm_phys_base;
	mutex_unlock(&syshw->lock);
	return error;
}
EXPORT_SYMBOL_GPL(f3rp70_syshw_get_brm_phys_base);

void __f3rp70_syshw_init_hw(struct f3rp70_syshw *syshw)
{
	writel(F3RP70_SYSHW_LED_CTL_MODE | F3RP70_SYSHW_LED_CTL_OUT_EN,
	       syshw->reg_led + F3RP70_SYSHW_REG_LED_CTL);
}

int __f3rp70_syshw_publish(struct f3rp70_syshw *syshw)
{
	mutex_lock(&f3rp70_syshw_registry_lock);
	if (f3rp70_syshw_registered) {
		mutex_unlock(&f3rp70_syshw_registry_lock);
		return -EBUSY;
	}
	mutex_lock(&syshw->lock);
	syshw->live = true;
	mutex_unlock(&syshw->lock);
	f3rp70_syshw_registered = syshw;
	mutex_unlock(&f3rp70_syshw_registry_lock);
	return 0;
}

void __f3rp70_syshw_unpublish(struct f3rp70_syshw *syshw)
{
	mutex_lock(&f3rp70_syshw_registry_lock);
	if (f3rp70_syshw_registered == syshw)
		f3rp70_syshw_registered = NULL;
	mutex_lock(&syshw->lock);
	syshw->live = false;
	mutex_unlock(&syshw->lock);
	mutex_unlock(&f3rp70_syshw_registry_lock);
}
