// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/module.h>

#include "f3rp70_sram_internal.h"

#define F3RP70_SRAM_MTD_ERASE_FILL	0xffU

/* Restrict partition parsing to DT fixed-partitions (ignore cmdlinepart). */
static const char * const f3rp70_sram_mtd_part_probe_types[] = {
	"ofpart",
	NULL,
};

static struct f3rp70_sram *f3rp70_sram_mtd_find_owner(struct mtd_info *mtd)
{
	return mtd_get_master(mtd)->priv;
}

/*
 * On Linux 6.12, unbinding while /dev/mtd1 is open makes mtd_device_unregister()
 * return -EBUSY while platform remove() still proceeds, which would UAF sram.
 * Track active MTD users with mtd_users + completion so remove() drains open
 * handles before unregistering.
 */
static int f3rp70_sram_mtd_get_device(struct mtd_info *mtd)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);

	if (!sram || !refcount_inc_not_zero(&sram->mtd_users))
		return -ENODEV;
	if (!READ_ONCE(sram->live)) {
		if (refcount_dec_and_test(&sram->mtd_users))
			complete(&sram->mtd_users_released);
		return -ENODEV;
	}

	return 0;
}

static void f3rp70_sram_mtd_put_device(struct mtd_info *mtd)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);

	if (sram && refcount_dec_and_test(&sram->mtd_users))
		complete(&sram->mtd_users_released);
}

static int f3rp70_sram_mtd_read(struct mtd_info *mtd, loff_t from, size_t length,
				size_t *retlen, u_char *buffer)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	int ret = 0;

	if (retlen)
		*retlen = 0;
	if (!sram)
		return -ENODEV;
	if (!retlen || (length && !buffer) || from < 0 ||
	    (u64)from > F3RP70_SRAM_USER_SIZE ||
	    length > F3RP70_SRAM_USER_SIZE - (u64)from)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
	} else {
		if (length)
			memcpy_fromio(buffer,
				      (u8 __iomem *)sram->sram_base + from,
				      length);
		*retlen = length;
	}
	mutex_unlock(&sram->lock);
	return ret;
}

static int f3rp70_sram_mtd_write(struct mtd_info *mtd, loff_t to, size_t length,
				 size_t *retlen, const u_char *buffer)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	int ret = 0;

	if (retlen)
		*retlen = 0;
	if (!sram)
		return -ENODEV;
	if (!retlen || (length && !buffer) || to < 0 ||
	    (u64)to > F3RP70_SRAM_USER_SIZE ||
	    length > F3RP70_SRAM_USER_SIZE - (u64)to)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
	} else {
		if (length)
			memcpy_toio((u8 __iomem *)sram->sram_base + to, buffer,
				    length);
		*retlen = length;
	}
	mutex_unlock(&sram->lock);
	return ret;
}

static int f3rp70_sram_mtd_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	int ret = 0;

	if (!sram)
		return -ENODEV;
	if (!instr || instr->addr > F3RP70_SRAM_USER_SIZE ||
	    instr->len > F3RP70_SRAM_USER_SIZE - instr->addr)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else if (instr->len)
		memset_io((u8 __iomem *)sram->sram_base + instr->addr,
			  F3RP70_SRAM_MTD_ERASE_FILL, instr->len);
	mutex_unlock(&sram->lock);
	if (!ret)
		instr->fail_addr = MTD_FAIL_ADDR_UNKNOWN;
	return ret;
}

void __f3rp70_sram_mtd_init_info(struct f3rp70_sram *sram,
				 struct platform_device *pdev)
{
	sram->mtd.name = dev_name(&pdev->dev);
	sram->mtd.type = MTD_RAM;
	sram->mtd.flags = MTD_CAP_RAM;
	/* Cap MTD core at the 7.5 MiB user window so the trailing 512 KiB is never exposed. */
	sram->mtd.size = F3RP70_SRAM_USER_SIZE;
	sram->mtd.erasesize = PAGE_SIZE;
	sram->mtd.writesize = 1;
	sram->mtd.writebufsize = 1;
	sram->mtd.owner = THIS_MODULE;
	sram->mtd.priv = sram;
	sram->mtd.dev.parent = &pdev->dev;
	sram->mtd._read = f3rp70_sram_mtd_read;
	sram->mtd._write = f3rp70_sram_mtd_write;
	sram->mtd._erase = f3rp70_sram_mtd_erase;
	sram->mtd._get_device = f3rp70_sram_mtd_get_device;
	sram->mtd._put_device = f3rp70_sram_mtd_put_device;
	mtd_set_of_node(&sram->mtd, pdev->dev.of_node);
}

int __f3rp70_sram_mtd_register(struct f3rp70_sram *sram)
{
	return mtd_device_parse_register(&sram->mtd,
					 f3rp70_sram_mtd_part_probe_types, NULL,
					 NULL, 0);
}

int __f3rp70_sram_mtd_unregister(struct f3rp70_sram *sram)
{
	return mtd_device_unregister(&sram->mtd);
}

void __f3rp70_sram_mtd_wait_release(struct f3rp70_sram *sram)
{
	if (refcount_dec_and_test(&sram->mtd_users))
		complete(&sram->mtd_users_released);
	wait_for_completion(&sram->mtd_users_released);
}
