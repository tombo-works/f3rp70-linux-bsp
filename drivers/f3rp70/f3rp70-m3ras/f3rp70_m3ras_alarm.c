// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/msg.h>
#include <linux/string.h>

#include "f3rp70_m3ras_internal.h"

static int f3rp70_m3ras_alarm_set_pl_bits(struct f3rp70_m3ras *ras, u32 bits,
					  bool enable)
{
	u32 value = 0;
	int ret;

	ret = f3rp70_bus_ras_read_alarm_control(ras->bus, &value);
	if (ret)
		return ret;
	value = enable ? value | bits : value & ~bits;
	return f3rp70_bus_ras_write_alarm_control(ras->bus, value);
}

static void f3rp70_m3ras_alarm_log(struct f3rp70_m3ras *ras, const char *kind,
				   const char *message)
{
	char buffer[F3RP70_SRAM_LOG_MESSAGE_SIZE] = { 0 };
	int ret;

	if (!ras->sram) {
		dev_err_ratelimited(ras->dev,
				    "RAS %s SRAM log unavailable\n", kind);
		return;
	}
	strscpy(buffer, message, sizeof(buffer));
	ret = f3rp70_sram_log_add(ras->sram, buffer);
	if (ret)
		dev_err_ratelimited(ras->dev,
				    "RAS %s SRAM log failed: %d\n", kind, ret);
}

static void f3rp70_m3ras_alarm_send(struct f3rp70_m3ras *ras, int qid,
				    long type, const void *text, size_t size,
				    const char *kind)
{
	long ret;

	if (qid < 0)
		return;
	ret = f3rp70_do_msgsnd(qid, type, text, size);
	if (ret)
		dev_err_ratelimited(ras->dev,
				    "RAS %s notify send failed: %ld\n",
				    kind, ret);
}

static int f3rp70_m3ras_alarm_mask_fail_controls(struct f3rp70_m3ras *ras)
{
	int line_ret, power_ret;

	line_ret = f3rp70_bus_ras_write_control(ras->bus, F3RP70_BUS_RAS_LINE,
						0);
	power_ret = f3rp70_bus_ras_write_control(ras->bus, F3RP70_BUS_RAS_POWER,
						 0);
	return line_ret ? line_ret : power_ret;
}

int __f3rp70_m3ras_alarm_init(struct f3rp70_m3ras *ras)
{
	int ret;

	ras->fail_qid = -1;
	ras->heat_qid = -1;
	ras->stopping = true;

	ret = f3rp70_m3ras_alarm_mask_fail_controls(ras);
	if (ret)
		return ret;
	ret = f3rp70_m3ras_alarm_set_pl_bits(ras,
					     F3RP70_M3RAS_HEAT_BIT |
					     F3RP70_M3RAS_BATTERY_BIT, false);
	if (ret)
		return ret;
	ras->stopping = false;
	return 0;
}

int __f3rp70_m3ras_alarm_register_fail(struct f3rp70_m3ras *ras, int mode,
				       int qid)
{
	u8 orig_line = 0, power = 0, line = 0;
	int ret;

	if (ras->stopping)
		return -ENODEV;
	if (qid < 0)
		return -EINVAL;

	ret = f3rp70_bus_ras_read_control(ras->bus, F3RP70_BUS_RAS_LINE,
					  &orig_line);
	if (!ret)
		ret = f3rp70_bus_ras_read_control(ras->bus,
						  F3RP70_BUS_RAS_POWER, &power);
	if (ret)
		return ret;

	/*
	 * 4.14 f3rp7x_ras.c mode convention: mode == 0 enables power-supply
	 * blackout detection (BIC intacf), whereas mode != 0 selects line
	 * voltage drop detection (BIC intlf).
	 */
	line = orig_line;
	if (!mode) {
		line &= ~F3RP70_M3RAS_FAIL_CONTROL;
		power |= F3RP70_M3RAS_FAIL_CONTROL;
	} else {
		line |= F3RP70_M3RAS_FAIL_CONTROL;
		power &= ~F3RP70_M3RAS_FAIL_CONTROL;
	}

	ret = f3rp70_bus_ras_write_control(ras->bus, F3RP70_BUS_RAS_LINE, line);
	if (ret)
		return ret;

	ret = f3rp70_bus_ras_write_control(ras->bus, F3RP70_BUS_RAS_POWER,
					   power);
	if (ret) {
		f3rp70_bus_ras_write_control(ras->bus, F3RP70_BUS_RAS_LINE,
					     orig_line);
		return ret;
	}

	ras->fail_qid = qid;
	return 0;
}

int __f3rp70_m3ras_alarm_register_heat(struct f3rp70_m3ras *ras, int qid)
{
	int ret;

	if (ras->stopping)
		return -ENODEV;
	if (qid < 0)
		return -EINVAL;

	ret = f3rp70_m3ras_alarm_set_pl_bits(ras, F3RP70_M3RAS_HEAT_BIT, true);
	if (ret)
		return ret;
	ras->heat_qid = qid;
	return 0;
}

int __f3rp70_m3ras_alarm_enable_monitors(struct f3rp70_m3ras *ras)
{
	if (ras->stopping)
		return 0;
	return f3rp70_m3ras_alarm_set_pl_bits(ras,
					      F3RP70_M3RAS_HEAT_BIT |
					      F3RP70_M3RAS_BATTERY_BIT, true);
}

int __f3rp70_m3ras_alarm_handle_fail(struct f3rp70_m3ras *ras)
{
	u8 line = 0, power = 0;
	u16 message;
	int ret, clear_ret, mask_ret;

	if (ras->stopping)
		return 0;
	f3rp70_m3ras_alarm_log(ras, "fail",
			       "[SYSTEM] blackout failure alarm");
	ret = f3rp70_bus_ras_read_status(ras->bus, F3RP70_BUS_RAS_LINE, &line);
	if (!ret)
		/*
		 * Legacy 4.14 ISR quirk preserved for ABI compatibility:
		 * BIC_POWER reads control (intacf) instead of status (intast),
		 * then clears bit 0 of that value when writing back to status.
		 */
		ret = f3rp70_bus_ras_read_control(ras->bus,
						  F3RP70_BUS_RAS_POWER, &power);

	/*
	 * One-shot mask both BIC fail controls before clearing status so a
	 * persistently asserted level-triggered power-fail line cannot storm
	 * the RT IRQ thread or overwrite the SRAM log.
	 */
	mask_ret = f3rp70_m3ras_alarm_mask_fail_controls(ras);
	if (ret) {
		dev_err_ratelimited(ras->dev,
				    "RAS fail HW read failed: %d\n", ret);
		return mask_ret ? mask_ret : 1;
	}
	if (mask_ret)
		dev_err_ratelimited(ras->dev,
				    "RAS fail HW mask failed: %d\n", mask_ret);

	clear_ret = f3rp70_bus_ras_write_status(ras->bus, F3RP70_BUS_RAS_LINE,
						line & ~F3RP70_M3RAS_FAIL_STATUS);
	ret = f3rp70_bus_ras_write_status(ras->bus, F3RP70_BUS_RAS_POWER,
					  power & ~F3RP70_M3RAS_FAIL_STATUS);
	if (clear_ret || ret)
		dev_err_ratelimited(ras->dev,
				    "RAS fail HW status clear failed: %d\n",
				    clear_ret ? clear_ret : ret);

	message = (power ? F3RP70_M3RAS_FAIL_MSG_POWER : 0U) |
		  (line ? F3RP70_M3RAS_FAIL_MSG_LINE : 0U);
	f3rp70_m3ras_alarm_send(ras, ras->fail_qid, F3RP70_M3RAS_FAIL_TYPE,
				&message, sizeof(message), "fail");
	return mask_ret ? mask_ret : 1;
}

int __f3rp70_m3ras_alarm_handle_pl(struct f3rp70_m3ras *ras)
{
	u32 ctl = 0, sts = 0;
	int handled = 0;
	int ret, mask_ret = 0;

	if (ras->stopping)
		return 0;
	ret = f3rp70_bus_ras_read_alarm_control(ras->bus, &ctl);
	if (!ret)
		ret = f3rp70_bus_ras_read_alarm_status(ras->bus, &sts);
	if (ret) {
		dev_err_ratelimited(ras->dev,
				    "RAS PL alarm HW read failed: %d\n", ret);
		return ret;
	}
	if ((ctl & F3RP70_M3RAS_HEAT_BIT) && (sts & F3RP70_M3RAS_HEAT_BIT)) {
		f3rp70_m3ras_alarm_log(ras, "heat",
				       "[SYSTEM] thermal runaway alarm");
		ret = f3rp70_m3ras_alarm_set_pl_bits(ras,
						     F3RP70_M3RAS_HEAT_BIT,
						     false);
		if (ret) {
			mask_ret = ret;
			dev_err_ratelimited(ras->dev,
					    "RAS heat HW mask failed: %d\n",
					    ret);
		}
		f3rp70_m3ras_alarm_send(ras, ras->heat_qid,
					F3RP70_M3RAS_HEAT_TYPE, NULL, 0,
					"heat");
		handled = 1;
	}
	if ((ctl & F3RP70_M3RAS_BATTERY_BIT) &&
	    (sts & F3RP70_M3RAS_BATTERY_BIT)) {
		f3rp70_m3ras_alarm_log(ras, "battery",
				       "[SYSTEM] battery power down alarm");
		ret = f3rp70_m3ras_alarm_set_pl_bits(ras,
						     F3RP70_M3RAS_BATTERY_BIT,
						     false);
		if (ret) {
			if (!mask_ret)
				mask_ret = ret;
			dev_err_ratelimited(ras->dev,
					    "RAS battery HW mask failed: %d\n",
					    ret);
		}
		handled = 1;
	}
	return mask_ret ? mask_ret : handled;
}

void __f3rp70_m3ras_alarm_stop(struct f3rp70_m3ras *ras)
{
	ras->stopping = true;
	ras->fail_qid = -1;
	ras->heat_qid = -1;
	f3rp70_m3ras_alarm_mask_fail_controls(ras);
	f3rp70_m3ras_alarm_set_pl_bits(ras,
				       F3RP70_M3RAS_HEAT_BIT |
				       F3RP70_M3RAS_BATTERY_BIT, false);
}
