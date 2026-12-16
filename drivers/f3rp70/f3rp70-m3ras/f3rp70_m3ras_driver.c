// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/msg.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "f3rp70_m3ras_internal.h"

void __f3rp70_m3ras_driver_free(struct kref *ref)
{
	struct f3rp70_m3ras *ras = container_of(ref, struct f3rp70_m3ras, ref);

	put_device(ras->dev);
	mutex_destroy(&ras->lock);
	kfree(ras);
}

static enum f3rp70_bus_ras_source f3rp70_m3ras_driver_bus_src(enum f3rp70_m3ras_bic_source src)
{
	return src == F3RP70_M3RAS_BIC_POWER ? F3RP70_BUS_RAS_POWER :
					       F3RP70_BUS_RAS_LINE;
}

static int f3rp70_m3ras_driver_read_bic_ctrl(void *context,
					     enum f3rp70_m3ras_bic_source src,
					     u8 *value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_read_control(ras->bus,
					   f3rp70_m3ras_driver_bus_src(src),
					   value);
}

static int f3rp70_m3ras_driver_write_bic_ctrl(void *context,
					      enum f3rp70_m3ras_bic_source src,
					      u8 value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_write_control(ras->bus,
					    f3rp70_m3ras_driver_bus_src(src),
					    value);
}

static int f3rp70_m3ras_driver_read_bic_sts(void *context,
					    enum f3rp70_m3ras_bic_source src,
					    u8 *value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_read_status(ras->bus,
					  f3rp70_m3ras_driver_bus_src(src),
					  value);
}

static int f3rp70_m3ras_driver_write_bic_sts(void *context,
					     enum f3rp70_m3ras_bic_source src,
					     u8 value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_write_status(ras->bus,
					   f3rp70_m3ras_driver_bus_src(src),
					   value);
}

static int f3rp70_m3ras_driver_read_alarm_ctrl(void *context, u32 *value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_read_alarm_control(ras->bus, value);
}

static int f3rp70_m3ras_driver_write_alarm_ctrl(void *context, u32 value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_write_alarm_control(ras->bus, value);
}

static int f3rp70_m3ras_driver_read_alarm_sts(void *context, u32 *value)
{
	struct f3rp70_m3ras *ras = context;

	return f3rp70_bus_ras_read_alarm_status(ras->bus, value);
}

static void f3rp70_m3ras_driver_failed(void *context,
				       enum f3rp70_m3ras_failure_stage stage,
				       long error)
{
	struct f3rp70_m3ras *ras = context;
	struct f3rp70_m3ras_diag *diag = &ras->diag[stage];

	diag->failures++;
	if (!diag->reported || diag->error != error)
		dev_err(ras->dev, "RAS failure stage=%u error=%ld failures=%llu\n",
			stage, error, diag->failures);
	else
		dev_err_ratelimited(ras->dev,
				    "RAS repeated failure stage=%u error=%ld failures=%llu\n",
				    stage, error, diag->failures);
	diag->error = error;
	diag->reported = true;
}

static void f3rp70_m3ras_driver_recovered(struct f3rp70_m3ras *ras,
					  enum f3rp70_m3ras_failure_stage stage)
{
	if (ras->diag[stage].reported) {
		dev_info(ras->dev, "RAS recovered stage=%u failures=%llu\n",
			 stage, ras->diag[stage].failures);
		ras->diag[stage].reported = false;
	}
}

static int f3rp70_m3ras_driver_log(void *context,
				   enum f3rp70_m3ras_failure_stage stage,
				   const char *message)
{
	struct f3rp70_m3ras *ras = context;
	char buffer[F3RP70_SRAM_LOG_MESSAGE_SIZE] = { 0 };
	int ret;

	if (!ras->sram)
		return -ENODEV;

	strscpy(buffer, message, sizeof(buffer));
	ret = f3rp70_sram_log_add(ras->sram, buffer);
	if (!ret)
		f3rp70_m3ras_driver_recovered(ras, stage);
	return ret;
}

static long f3rp70_m3ras_driver_send(void *context, int qid, long type,
				     const void *text, size_t size)
{
	struct f3rp70_m3ras *ras = context;
	long ret = f3rp70_do_msgsnd(qid, type, text, size);

	if (!ret)
		f3rp70_m3ras_driver_recovered(ras,
					      type == F3RP70_M3RAS_FAIL_TYPE ?
					      F3RP70_M3RAS_FAIL_SEND :
					      F3RP70_M3RAS_HEAT_SEND);
	return ret;
}

static irqreturn_t f3rp70_m3ras_driver_irq_thread(int irq, void *context)
{
	struct f3rp70_m3ras *ras = context;
	irqreturn_t result = IRQ_NONE;
	int handled;

	mutex_lock(&ras->lock);
	if (!ras->alarm.stopping) {
		if (irq == ras->fail_irq) {
			handled = f3rp70_m3ras_alarm_handle_fail(&ras->alarm);
			if (handled < 0 && ras->fail_irq_enabled) {
				disable_irq_nosync(ras->fail_irq);
				ras->fail_irq_enabled = false;
			}
			result = handled ? IRQ_HANDLED : IRQ_NONE;
		} else {
			handled = f3rp70_m3ras_alarm_handle_pl(&ras->alarm);
			if (handled < 0 && ras->alarm_irq_enabled) {
				disable_irq_nosync(ras->alarm_irq);
				ras->alarm_irq_enabled = false;
			}
			result = handled ? IRQ_HANDLED : IRQ_NONE;
		}
	}
	mutex_unlock(&ras->lock);
	return result;
}

static int f3rp70_m3ras_driver_acquire_sram(struct device *dev,
					    struct f3rp70_m3ras *ras)
{
	struct device_node *sram_node;
	struct platform_device *sram_pdev;
	struct device_link *link;
	int ret;

	if (!dev->parent || !dev->parent->of_node)
		return 0;

	sram_node = of_parse_phandle(dev->parent->of_node, "ykgw,sram", 0);
	if (!sram_node)
		return 0;

	sram_pdev = of_find_device_by_node(sram_node);
	of_node_put(sram_node);
	if (!sram_pdev)
		return -EPROBE_DEFER;

	ret = f3rp70_sram_get(&sram_pdev->dev, &ras->sram);
	if (ret) {
		put_device(&sram_pdev->dev);
		return ret;
	}

	link = device_link_add(dev, &sram_pdev->dev, DL_FLAG_AUTOREMOVE_CONSUMER);
	put_device(&sram_pdev->dev);
	if (!link) {
		f3rp70_sram_put(ras->sram);
		ras->sram = NULL;
		return -ENOMEM;
	}
	return 0;
}

static void f3rp70_m3ras_driver_stop(struct f3rp70_m3ras *ras)
{
	mutex_lock(&ras->lock);
	if (!ras->alarm.stopping)
		f3rp70_m3ras_alarm_stop(&ras->alarm);
	if (ras->fail_irq_enabled) {
		disable_irq_nosync(ras->fail_irq);
		ras->fail_irq_enabled = false;
	}
	if (ras->alarm_irq_enabled) {
		disable_irq_nosync(ras->alarm_irq);
		ras->alarm_irq_enabled = false;
	}
	mutex_unlock(&ras->lock);
	if (ras->fail_irq >= 0)
		synchronize_irq(ras->fail_irq);
	if (ras->alarm_irq >= 0)
		synchronize_irq(ras->alarm_irq);
}

static int f3rp70_m3ras_driver_get_irq(struct platform_device *pdev,
				       const char *name, unsigned int index)
{
	if (platform_get_resource_byname(pdev, IORESOURCE_IRQ, "fail") ||
	    platform_get_resource_byname(pdev, IORESOURCE_IRQ, "alarm"))
		return platform_get_irq_byname_optional(pdev, name);
	return platform_get_irq_optional(pdev, index);
}

static int f3rp70_m3ras_driver_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct f3rp70_m3ras *ras;
	struct f3rp70_m3ras_hw_ops hw = { 0 };
	struct f3rp70_m3ras_services services;
	u32 alarm_ctl = 0;
	int ret;

	if (!dev->parent)
		return dev_err_probe(dev, -EINVAL, "bus parent missing\n");

	ras = kzalloc(sizeof(*ras), GFP_KERNEL);
	if (!ras)
		return -ENOMEM;

	ras->dev = get_device(dev);
	kref_init(&ras->ref);
	mutex_init(&ras->lock);
	f3rp70_m3ras_lr_init(&ras->lr_state);
	ras->fail_irq = -1;
	ras->alarm_irq = -1;

	ret = f3rp70_bus_get(dev->parent, &ras->bus);
	if (ret)
		goto err_put_ctx;

	ret = f3rp70_m3ras_driver_acquire_sram(dev, ras);
	if (ret)
		goto err_put_bus;

	/* Probe PL ICR alarm availability through Level 1 f3rp70-bus. */
	ras->pl_alarm_ready =
		f3rp70_bus_ras_read_alarm_control(ras->bus, &alarm_ctl) == 0;

	hw = (struct f3rp70_m3ras_hw_ops) {
		.context = ras,
		.read_bic_control = f3rp70_m3ras_driver_read_bic_ctrl,
		.write_bic_control = f3rp70_m3ras_driver_write_bic_ctrl,
		.read_bic_status = f3rp70_m3ras_driver_read_bic_sts,
		.write_bic_status = f3rp70_m3ras_driver_write_bic_sts,
		.read_alarm_control = ras->pl_alarm_ready ?
				      f3rp70_m3ras_driver_read_alarm_ctrl : NULL,
		.write_alarm_control = ras->pl_alarm_ready ?
				       f3rp70_m3ras_driver_write_alarm_ctrl : NULL,
		.read_alarm_status = ras->pl_alarm_ready ?
				     f3rp70_m3ras_driver_read_alarm_sts : NULL,
	};
	services = (struct f3rp70_m3ras_services) {
		.context = ras,
		.log = f3rp70_m3ras_driver_log,
		.send = f3rp70_m3ras_driver_send,
		.failed = f3rp70_m3ras_driver_failed,
	};
	ret = f3rp70_m3ras_alarm_init(&ras->alarm, &hw, &services);
	if (ret)
		goto err_put_sram;

	ret = f3rp70_m3ras_driver_get_irq(pdev, "fail", 0);
	if (ret < 0 && ret != -ENXIO)
		goto err_put_sram;
	if (ret >= 0) {
		ras->fail_irq = ret;
		ret = request_threaded_irq(ras->fail_irq, NULL,
					   f3rp70_m3ras_driver_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3ras-fail", ras);
		if (ret) {
			ras->fail_irq = -1;
			goto err_put_sram;
		}
	}

	ret = f3rp70_m3ras_driver_get_irq(pdev, "alarm", 1);
	if (ret < 0 && ret != -ENXIO)
		goto err_free_fail_irq;
	if (ret >= 0) {
		ras->alarm_irq = ret;
		ret = request_threaded_irq(ras->alarm_irq, NULL,
					   f3rp70_m3ras_driver_irq_thread,
					   IRQF_ONESHOT | IRQF_NO_AUTOEN,
					   "f3rp70-m3ras-alarm", ras);
		if (ret) {
			ras->alarm_irq = -1;
			goto err_free_fail_irq;
		}
	}

	platform_set_drvdata(pdev, ras);

	mutex_lock(&ras->lock);
	if (ras->fail_irq >= 0) {
		enable_irq(ras->fail_irq);
		ras->fail_irq_enabled = true;
	}
	if (ras->alarm_irq >= 0) {
		if (ras->pl_alarm_ready) {
			ret = f3rp70_m3ras_alarm_enable_monitors(&ras->alarm);
			if (ret)
				dev_warn(dev, "failed to arm PL alarm monitors: %d\n",
					 ret);
		}
		enable_irq(ras->alarm_irq);
		ras->alarm_irq_enabled = true;
	}
	mutex_unlock(&ras->lock);

	ras->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR,
		.name = "m3ras",
		.fops = &__f3rp70_m3ras_chrdev_fops,
		.parent = dev,
		.mode = 0666,
	};
	ret = misc_register(&ras->misc);
	if (ret)
		goto err_stop_irq;

	dev_info(dev, "ready; minor=%d fail_irq=%d alarm_irq=%d\n",
		 ras->misc.minor, ras->fail_irq, ras->alarm_irq);
	return 0;

err_stop_irq:
	f3rp70_m3ras_driver_stop(ras);
	platform_set_drvdata(pdev, NULL);
	if (ras->alarm_irq >= 0)
		free_irq(ras->alarm_irq, ras);
err_free_fail_irq:
	if (ras->fail_irq >= 0)
		free_irq(ras->fail_irq, ras);
err_put_sram:
	f3rp70_sram_put(ras->sram);
	ras->sram = NULL;
err_put_bus:
	f3rp70_bus_put(ras->bus);
	ras->bus = NULL;
err_put_ctx:
	kref_put(&ras->ref, __f3rp70_m3ras_driver_free);
	return dev_err_probe(dev, ret, "m3ras probe failed\n");
}

static void f3rp70_m3ras_driver_remove(struct platform_device *pdev)
{
	struct f3rp70_m3ras *ras = platform_get_drvdata(pdev);

	misc_deregister(&ras->misc);
	f3rp70_m3ras_driver_stop(ras);
	if (ras->alarm_irq >= 0)
		free_irq(ras->alarm_irq, ras);
	if (ras->fail_irq >= 0)
		free_irq(ras->fail_irq, ras);
	f3rp70_sram_put(ras->sram);
	ras->sram = NULL;
	f3rp70_bus_put(ras->bus);
	ras->bus = NULL;
	platform_set_drvdata(pdev, NULL);
	dev_info(&pdev->dev, "removed\n");
	kref_put(&ras->ref, __f3rp70_m3ras_driver_free);
}

static struct platform_driver f3rp70_m3ras_driver = {
	.probe = f3rp70_m3ras_driver_probe,
	.remove = f3rp70_m3ras_driver_remove,
	.driver = {
		.name = "f3rp70-m3ras",
	},
};
module_platform_driver(f3rp70_m3ras_driver);

MODULE_DESCRIPTION("F3RP70 M3 RAS failure and alarm notification driver");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
