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

#include "f3rp70_m3ras_alarm.h"

static bool f3rp70_m3ras_alarm_has_pl(const struct f3rp70_m3ras_alarm *alarm)
{
	return alarm->hw.read_alarm_control && alarm->hw.write_alarm_control &&
	       alarm->hw.read_alarm_status;
}

static int f3rp70_m3ras_alarm_set_pl_bits(struct f3rp70_m3ras_alarm *alarm,
					  u32 bits, bool enable)
{
	u32 value = 0;
	int ret;

	if (!f3rp70_m3ras_alarm_has_pl(alarm))
		return 0;
	ret = alarm->hw.read_alarm_control(alarm->hw.context, &value);
	if (ret)
		return ret;
	value = enable ? value | bits : value & ~bits;
	return alarm->hw.write_alarm_control(alarm->hw.context, value);
}

static void f3rp70_m3ras_alarm_log(struct f3rp70_m3ras_alarm *alarm,
				   enum f3rp70_m3ras_failure_stage stage,
				   const char *message)
{
	int error = alarm->services.log(alarm->services.context, stage, message);

	if (error)
		alarm->services.failed(alarm->services.context, stage, error);
}

static void f3rp70_m3ras_alarm_send(struct f3rp70_m3ras_alarm *alarm, int qid,
				    long type, const void *text, size_t size,
				    enum f3rp70_m3ras_failure_stage stage)
{
	long error;

	if (qid < 0)
		return;
	error = alarm->services.send(alarm->services.context, qid, type,
				     text, size);
	if (error)
		alarm->services.failed(alarm->services.context, stage, error);
}

static int f3rp70_m3ras_alarm_mask_fail_controls(struct f3rp70_m3ras_alarm *alarm)
{
	int line_ret, power_ret;

	line_ret = alarm->hw.write_bic_control(alarm->hw.context,
					       F3RP70_M3RAS_BIC_LINE, 0);
	power_ret = alarm->hw.write_bic_control(alarm->hw.context,
						F3RP70_M3RAS_BIC_POWER, 0);
	return line_ret ? line_ret : power_ret;
}

int f3rp70_m3ras_alarm_init(struct f3rp70_m3ras_alarm *alarm,
			    const struct f3rp70_m3ras_hw_ops *hw,
			    const struct f3rp70_m3ras_services *services)
{
	int ret;

	if (!alarm || !hw || !hw->read_bic_control || !hw->write_bic_control ||
	    !hw->read_bic_status || !hw->write_bic_status ||
	    (!!hw->read_alarm_control != !!hw->write_alarm_control) ||
	    (!!hw->read_alarm_control != !!hw->read_alarm_status) ||
	    !services || !services->log || !services->send || !services->failed)
		return -EINVAL;
	*alarm = (struct f3rp70_m3ras_alarm) {
		.hw = *hw,
		.services = *services,
		.fail_qid = -1,
		.heat_qid = -1,
		.stopping = true,
	};
	ret = f3rp70_m3ras_alarm_mask_fail_controls(alarm);
	if (ret)
		return ret;
	ret = f3rp70_m3ras_alarm_set_pl_bits(alarm,
					     F3RP70_M3RAS_HEAT_BIT |
					     F3RP70_M3RAS_BATTERY_BIT, false);
	if (ret)
		return ret;
	alarm->stopping = false;
	return 0;
}

int f3rp70_m3ras_alarm_register_fail(struct f3rp70_m3ras_alarm *alarm,
				     int mode, int qid)
{
	u8 orig_line = 0, power = 0, line = 0;
	int ret;

	if (!alarm)
		return -EINVAL;
	if (alarm->stopping)
		return -ENODEV;
	if (qid < 0)
		return -EINVAL;

	ret = alarm->hw.read_bic_control(alarm->hw.context,
					 F3RP70_M3RAS_BIC_LINE, &orig_line);
	if (!ret)
		ret = alarm->hw.read_bic_control(alarm->hw.context,
						 F3RP70_M3RAS_BIC_POWER, &power);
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

	ret = alarm->hw.write_bic_control(alarm->hw.context,
					  F3RP70_M3RAS_BIC_LINE, line);
	if (ret)
		return ret;

	ret = alarm->hw.write_bic_control(alarm->hw.context,
					  F3RP70_M3RAS_BIC_POWER, power);
	if (ret) {
		alarm->hw.write_bic_control(alarm->hw.context,
					    F3RP70_M3RAS_BIC_LINE, orig_line);
		return ret;
	}

	alarm->fail_qid = qid;
	return 0;
}

int f3rp70_m3ras_alarm_register_heat(struct f3rp70_m3ras_alarm *alarm, int qid)
{
	int ret;

	if (!alarm)
		return -EINVAL;
	if (alarm->stopping)
		return -ENODEV;
	if (qid < 0)
		return -EINVAL;
	if (!f3rp70_m3ras_alarm_has_pl(alarm))
		return -EOPNOTSUPP;
	ret = f3rp70_m3ras_alarm_set_pl_bits(alarm, F3RP70_M3RAS_HEAT_BIT,
					     true);
	if (ret)
		return ret;
	alarm->heat_qid = qid;
	return 0;
}

int f3rp70_m3ras_alarm_enable_monitors(struct f3rp70_m3ras_alarm *alarm)
{
	if (!alarm || alarm->stopping || !f3rp70_m3ras_alarm_has_pl(alarm))
		return 0;
	return f3rp70_m3ras_alarm_set_pl_bits(alarm,
					      F3RP70_M3RAS_HEAT_BIT |
					      F3RP70_M3RAS_BATTERY_BIT, true);
}

int f3rp70_m3ras_alarm_handle_fail(struct f3rp70_m3ras_alarm *alarm)
{
	u8 line = 0, power = 0;
	u16 message;
	int ret, clear_ret, mask_ret;

	if (!alarm || alarm->stopping)
		return 0;
	f3rp70_m3ras_alarm_log(alarm, F3RP70_M3RAS_FAIL_LOG,
			       "[SYSTEM] blackout failure alarm");
	ret = alarm->hw.read_bic_status(alarm->hw.context,
					F3RP70_M3RAS_BIC_LINE, &line);
	if (!ret)
		/*
		 * Legacy 4.14 ISR quirk preserved for ABI compatibility:
		 * BIC_POWER reads control (intacf) instead of status (intast),
		 * then clears bit 0 of that value when writing back to status.
		 */
		ret = alarm->hw.read_bic_control(alarm->hw.context,
						 F3RP70_M3RAS_BIC_POWER, &power);

	/*
	 * One-shot mask both BIC fail controls before clearing status so a
	 * persistently asserted level-triggered power-fail line cannot storm
	 * the RT IRQ thread or overwrite the SRAM log.
	 */
	mask_ret = f3rp70_m3ras_alarm_mask_fail_controls(alarm);
	if (ret) {
		alarm->services.failed(alarm->services.context,
				       F3RP70_M3RAS_FAIL_HW, ret);
		return mask_ret ? mask_ret : 1;
	}
	if (mask_ret)
		alarm->services.failed(alarm->services.context,
				       F3RP70_M3RAS_FAIL_HW, mask_ret);

	clear_ret = alarm->hw.write_bic_status(alarm->hw.context,
					       F3RP70_M3RAS_BIC_LINE,
					       line & ~F3RP70_M3RAS_FAIL_STATUS);
	ret = alarm->hw.write_bic_status(alarm->hw.context,
					 F3RP70_M3RAS_BIC_POWER,
					 power & ~F3RP70_M3RAS_FAIL_STATUS);
	if (clear_ret || ret)
		alarm->services.failed(alarm->services.context,
				       F3RP70_M3RAS_FAIL_HW,
				       clear_ret ? clear_ret : ret);

	message = (power ? F3RP70_M3RAS_FAIL_MSG_POWER : 0U) |
		  (line ? F3RP70_M3RAS_FAIL_MSG_LINE : 0U);
	f3rp70_m3ras_alarm_send(alarm, alarm->fail_qid,
				F3RP70_M3RAS_FAIL_TYPE,
				&message, sizeof(message),
				F3RP70_M3RAS_FAIL_SEND);
	return mask_ret ? mask_ret : 1;
}

int f3rp70_m3ras_alarm_handle_pl(struct f3rp70_m3ras_alarm *alarm)
{
	u32 ctl = 0, sts = 0;
	int handled = 0;
	int ret, mask_ret = 0;

	if (!alarm || alarm->stopping || !f3rp70_m3ras_alarm_has_pl(alarm))
		return 0;
	ret = alarm->hw.read_alarm_control(alarm->hw.context, &ctl);
	if (!ret)
		ret = alarm->hw.read_alarm_status(alarm->hw.context, &sts);
	if (ret) {
		alarm->services.failed(alarm->services.context,
				       F3RP70_M3RAS_FAIL_HW, ret);
		return ret;
	}
	if ((ctl & F3RP70_M3RAS_HEAT_BIT) && (sts & F3RP70_M3RAS_HEAT_BIT)) {
		f3rp70_m3ras_alarm_log(alarm, F3RP70_M3RAS_HEAT_LOG,
				       "[SYSTEM] thermal runaway alarm");
		ret = f3rp70_m3ras_alarm_set_pl_bits(alarm,
						     F3RP70_M3RAS_HEAT_BIT,
						     false);
		if (ret) {
			mask_ret = ret;
			alarm->services.failed(alarm->services.context,
					       F3RP70_M3RAS_FAIL_HW, ret);
		}
		f3rp70_m3ras_alarm_send(alarm, alarm->heat_qid,
					F3RP70_M3RAS_HEAT_TYPE,
					NULL, 0,
					F3RP70_M3RAS_HEAT_SEND);
		handled = 1;
	}
	if ((ctl & F3RP70_M3RAS_BATTERY_BIT) &&
	    (sts & F3RP70_M3RAS_BATTERY_BIT)) {
		f3rp70_m3ras_alarm_log(alarm, F3RP70_M3RAS_BATTERY_LOG,
				       "[SYSTEM] battery power down alarm");
		ret = f3rp70_m3ras_alarm_set_pl_bits(alarm,
						     F3RP70_M3RAS_BATTERY_BIT,
						     false);
		if (ret) {
			if (!mask_ret)
				mask_ret = ret;
			alarm->services.failed(alarm->services.context,
					       F3RP70_M3RAS_FAIL_HW, ret);
		}
		handled = 1;
	}
	return mask_ret ? mask_ret : handled;
}

void f3rp70_m3ras_alarm_stop(struct f3rp70_m3ras_alarm *alarm)
{
	if (!alarm)
		return;
	alarm->stopping = true;
	alarm->fail_qid = -1;
	alarm->heat_qid = -1;
	f3rp70_m3ras_alarm_mask_fail_controls(alarm);
	f3rp70_m3ras_alarm_set_pl_bits(alarm,
				       F3RP70_M3RAS_HEAT_BIT |
				       F3RP70_M3RAS_BATTERY_BIT, false);
}
