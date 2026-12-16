// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>

#include "f3rp70_m3sysctl_internal.h"
#include "f3rp70_m3sysctl_uapi.h"
#include "f3rp70_syshw.h"
#include "f3rp70_sram.h"

struct f3rp70_m3sysctl_led_bit {
	unsigned long select_bit;
	unsigned long value_bit;
	enum f3rp70_syshw_led_id id;
};

static const struct f3rp70_m3sysctl_led_bit f3rp70_m3sysctl_sys_leds[] = {
	{ M3SC_LED_RUN_OFF, LED_RUN_FLG, F3RP70_SYSHW_LED_RUN },
	{ M3SC_LED_ALM_OFF, LED_ALM_FLG, F3RP70_SYSHW_LED_ALM },
	{ M3SC_LED_ERR_OFF, LED_ERR_FLG, F3RP70_SYSHW_LED_ERR },
};

static const struct f3rp70_m3sysctl_led_bit f3rp70_m3sysctl_us_leds[] = {
	{ M3SC_LED_US1_OFF, LED_US1_FLG, F3RP70_SYSHW_LED_U1 },
	{ M3SC_LED_US2_OFF, LED_US2_FLG, F3RP70_SYSHW_LED_U2 },
	{ M3SC_LED_US3_OFF, LED_US3_FLG, F3RP70_SYSHW_LED_U3 },
};

static long
f3rp70_m3sysctl_chrdev_set_masked_leds(struct f3rp70_m3sysctl_priv *priv,
				       const struct f3rp70_m3sysctl_led_bit *map,
				       size_t count, unsigned long data)
{
	u32 led_mask = 0;
	u32 led_values = 0;
	size_t i;

	for (i = 0; i < count; i++) {
		if (data & map[i].select_bit) {
			led_mask |= BIT(map[i].id);
			if (data & map[i].value_bit)
				led_values |= BIT(map[i].id);
		}
	}

	return __f3rp70_m3sysctl_led_update(priv, led_mask, led_values);
}

static long
f3rp70_m3sysctl_chrdev_get_masked_leds(struct f3rp70_m3sysctl_priv *priv,
				       const struct f3rp70_m3sysctl_led_bit *map,
				       size_t count, unsigned long *data)
{
	unsigned long out = 0;
	u32 tmp;
	size_t i;
	int ret;

	ret = f3rp70_syshw_read_leds(priv->owner, &tmp);
	if (ret)
		return ret;

	for (i = 0; i < count; i++) {
		if (tmp & BIT(map[i].id))
			out |= map[i].value_bit;
	}

	*data = out;
	return 0;
}

static enum f3rp70_syshw_led_id f3rp70_m3sysctl_chrdev_single_led_id(unsigned int cmd)
{
	if (cmd == M3SC_SET_OS_LED || cmd == M3SC_GET_OS_LED)
		return F3RP70_SYSHW_LED_OS;
	if (cmd == M3SC_SET_SD1_LED || cmd == M3SC_GET_SD1_LED)
		return F3RP70_SYSHW_LED_SD1;
	return F3RP70_SYSHW_LED_SD2;
}

/*
 * ioctl operations
 */
static void f3rp70_m3sysctl_chrdev_dump_brm(struct device *dev, u64 brm_base,
					    const u32 brm[F3RP70_SYSHW_BRM_WORDS])
{
	size_t i;

	dev_info(dev, "BRAM register dump:\n");
	for (i = 0; i < F3RP70_SYSHW_BRM_WORDS; i += F3RP70_M3SYSCTL_BRM_ROW_WORDS) {
		dev_info(dev, "%08llx: %08x %08x %08x %08x\n",
			 (unsigned long long)(brm_base + i * sizeof(u32)),
			 brm[i], brm[i + 1], brm[i + 2], brm[i + 3]);
	}
}

static noinline long f3rp70_m3sysctl_chrdev_show_reg(struct f3rp70_m3sysctl_priv *priv)
{
	u32 brm[F3RP70_SYSHW_BRM_WORDS];
	struct device *dev;
	u64 brm_base = 0;
	int ret;

	mutex_lock(&priv->lifetime_lock);
	if (priv->removing) {
		mutex_unlock(&priv->lifetime_lock);
		return -ENODEV;
	}
	ret = f3rp70_syshw_get_brm_phys_base(priv->owner, &brm_base);
	if (!ret)
		ret = f3rp70_syshw_read_brm(priv->owner, brm);
	dev = priv->dev;
	mutex_unlock(&priv->lifetime_lock);

	/*
	 * Boards without a DT "brm" region report -EOPNOTSUPP; legacy 4.14
	 * M3SC_SHOW_REG succeeds silently with no output when BRM is absent.
	 */
	if (ret == -EOPNOTSUPP)
		return 0;
	if (ret)
		return ret;
	f3rp70_m3sysctl_chrdev_dump_brm(dev, brm_base, brm);
	return 0;
}

static noinline long
f3rp70_m3sysctl_chrdev_log_add(struct f3rp70_m3sysctl_priv *priv,
			       unsigned long arg)
{
	char logmsg[F3RP70_SRAM_LOG_MESSAGE_SIZE];
	long ret;

	if (copy_from_user(logmsg, (void __user *)arg, sizeof(logmsg)))
		return -EFAULT;

	mutex_lock(&priv->lifetime_lock);
	if (priv->removing || !priv->sram)
		ret = -ENODEV;
	else
		ret = f3rp70_sram_log_add(priv->sram, logmsg);
	mutex_unlock(&priv->lifetime_lock);
	return ret;
}

static bool f3rp70_m3sysctl_chrdev_cmd_reads_user(unsigned int cmd)
{
	switch (cmd) {
	case M3SC_SET_LED:
	case M3SC_SET_US_LED:
	case M3SC_SET_OS_LED:
	case M3SC_SET_SD1_LED:
	case M3SC_SET_SD2_LED:
		return true;
	default:
		return false;
	}
}

static bool f3rp70_m3sysctl_chrdev_cmd_writes_user(unsigned int cmd)
{
	switch (cmd) {
	case M3SC_GET_LED:
	case M3SC_GET_US_LED:
	case M3SC_GET_OS_LED:
	case M3SC_GET_SD1_LED:
	case M3SC_GET_SD2_LED:
	case M3SC_GET_SW:
	case M3SC_CHECK_BAT:
		return true;
	default:
		return false;
	}
}

static long f3rp70_m3sysctl_chrdev_ioctl_locked(struct f3rp70_m3sysctl_priv *priv,
						unsigned int cmd,
						unsigned long *data)
{
	u32 tmp;
	u32 led_mask;
	u32 led_values;
	int ret;

	switch (cmd) {
	case M3SC_SET_LED:
		return f3rp70_m3sysctl_chrdev_set_masked_leds(priv,
							      f3rp70_m3sysctl_sys_leds,
							      ARRAY_SIZE(f3rp70_m3sysctl_sys_leds),
							      *data);

	case M3SC_GET_LED:
		return f3rp70_m3sysctl_chrdev_get_masked_leds(priv,
							      f3rp70_m3sysctl_sys_leds,
							      ARRAY_SIZE(f3rp70_m3sysctl_sys_leds),
							      data);

	case M3SC_SET_US_LED:
		return f3rp70_m3sysctl_chrdev_set_masked_leds(priv,
							      f3rp70_m3sysctl_us_leds,
							      ARRAY_SIZE(f3rp70_m3sysctl_us_leds),
							      *data);

	case M3SC_GET_US_LED:
		return f3rp70_m3sysctl_chrdev_get_masked_leds(priv,
							      f3rp70_m3sysctl_us_leds,
							      ARRAY_SIZE(f3rp70_m3sysctl_us_leds),
							      data);

	case M3SC_SET_OS_LED:
	case M3SC_SET_SD1_LED:
	case M3SC_SET_SD2_LED:
		if (*data > 1)
			dev_warn_ratelimited(priv->dev,
					     "ioctl 0x%08x received noncanonical LED value %lu; treating as ON\n",
					     cmd, *data);

		led_mask = BIT(f3rp70_m3sysctl_chrdev_single_led_id(cmd));
		led_values = *data ? led_mask : 0;
		return __f3rp70_m3sysctl_led_update(priv, led_mask, led_values);

	case M3SC_GET_OS_LED:
	case M3SC_GET_SD1_LED:
	case M3SC_GET_SD2_LED:
		ret = f3rp70_syshw_read_leds(priv->owner, &tmp);
		if (ret)
			return ret;
		*data = !!(tmp & BIT(f3rp70_m3sysctl_chrdev_single_led_id(cmd)));
		return 0;

	case M3SC_GET_SW:
		ret = f3rp70_syshw_read_mode(priv->owner, &tmp);
		if (ret)
			return ret;
		*data = tmp;
		return 0;

	case M3SC_CHECK_BAT:
		ret = f3rp70_syshw_read_battery(priv->owner, &tmp);
		if (ret)
			return ret;
		*data = tmp;
		return 0;

	case M3SC_LOG_CLR:
		if (!priv->sram)
			return -ENODEV;
		return f3rp70_sram_log_clear(priv->sram);

	default:
		return -EINVAL;
	}
}

static int f3rp70_m3sysctl_chrdev_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct f3rp70_m3sysctl_priv *priv =
		container_of(misc, struct f3rp70_m3sysctl_priv, misc);
	int ret = 0;

	mutex_lock(&priv->lifetime_lock);
	if (priv->removing) {
		ret = -ENODEV;
	} else {
		kref_get(&priv->ref);
		file->private_data = priv;
	}
	mutex_unlock(&priv->lifetime_lock);
	return ret;
}

static int f3rp70_m3sysctl_chrdev_release(struct inode *inode, struct file *file)
{
	struct f3rp70_m3sysctl_priv *priv = file->private_data;

	kref_put(&priv->ref, __f3rp70_m3sysctl_driver_priv_free);
	return 0;
}

static long f3rp70_m3sysctl_chrdev_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct f3rp70_m3sysctl_priv *priv = file->private_data;
	unsigned long data = 0;
	bool writes_user;
	long ret;

	if (cmd == M3SC_SHOW_REG)
		return f3rp70_m3sysctl_chrdev_show_reg(priv);
	if (cmd == M3SC_LOG_ADD)
		return f3rp70_m3sysctl_chrdev_log_add(priv, arg);

	/* Keep all copy_{from,to}_user() strictly outside priv->lifetime_lock. */
	if (f3rp70_m3sysctl_chrdev_cmd_reads_user(cmd) &&
	    copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	writes_user = f3rp70_m3sysctl_chrdev_cmd_writes_user(cmd);

	mutex_lock(&priv->lifetime_lock);
	if (priv->removing)
		ret = -ENODEV;
	else
		ret = f3rp70_m3sysctl_chrdev_ioctl_locked(priv, cmd, &data);
	mutex_unlock(&priv->lifetime_lock);

	if (!ret && writes_user &&
	    copy_to_user((void __user *)arg, &data, sizeof(data)))
		return -EFAULT;
	return ret;
}

const struct file_operations __f3rp70_m3sysctl_chrdev_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_m3sysctl_chrdev_open,
	.release = f3rp70_m3sysctl_chrdev_release,
	.unlocked_ioctl = f3rp70_m3sysctl_chrdev_ioctl,
};
