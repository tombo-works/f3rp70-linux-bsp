// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/errno.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/module.h>

#include "f3rp70_sram_internal.h"

#define F3RP70_SRAM_MTD_ERASE_FILL	0xffU

static const char * const f3rp70_sram_mtd_part_probe_types[] = {
	NULL,
};

static int f3rp70_sram_mtd_read_io(void *context, u64 offset, size_t length, u8 *buffer)
{
	struct f3rp70_sram *sram = context;

	memcpy_fromio(buffer, (u8 __iomem *)sram->sram_base + offset, length);
	return 0;
}

static int f3rp70_sram_mtd_write_io(void *context, u64 offset, size_t length, const u8 *buffer)
{
	struct f3rp70_sram *sram = context;

	memcpy_toio((u8 __iomem *)sram->sram_base + offset, buffer, length);
	return 0;
}

static int f3rp70_sram_mtd_erase_io(void *context, u64 offset, size_t length)
{
	struct f3rp70_sram *sram = context;

	memset_io((u8 __iomem *)sram->sram_base + offset,
		  F3RP70_SRAM_MTD_ERASE_FILL, length);
	return 0;
}

void __f3rp70_sram_mtd_init_io(struct f3rp70_sram *sram)
{
	sram->user_area_io.context = sram;
	sram->user_area_io.read = f3rp70_sram_mtd_read_io;
	sram->user_area_io.write = f3rp70_sram_mtd_write_io;
	sram->user_area_io.erase = f3rp70_sram_mtd_erase_io;
}

static struct f3rp70_sram *f3rp70_sram_mtd_find_owner(struct mtd_info *mtd)
{
	return mtd_get_master(mtd)->priv;
}

static int f3rp70_sram_mtd_get_device(struct mtd_info *mtd)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);

	if (!sram || !refcount_inc_not_zero(&sram->mtd_users))
		return -ENODEV;
	if (!READ_ONCE(sram->accepting_mtd)) {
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

static int f3rp70_sram_mtd_read(struct mtd_info *mtd, loff_t from, size_t length, size_t *retlen,
				u_char *buffer)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	s64 user_offset = 0;
	int ret;

	if (retlen)
		*retlen = 0;
	if (!sram)
		return -ENODEV;
	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else if (!retlen)
		ret = -EINVAL;
	else
		ret = f3rp70_sram_user_area_partition_offset(from, length, &user_offset);
	if (!ret)
		ret = f3rp70_sram_user_area_read(&sram->user_area_io, user_offset, length, retlen,
						 buffer);
	if (ret && retlen)
		*retlen = 0;
	mutex_unlock(&sram->lock);
	return ret;
}

static int f3rp70_sram_mtd_write(struct mtd_info *mtd, loff_t to, size_t length, size_t *retlen,
				 const u_char *buffer)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	s64 user_offset = 0;
	int ret;

	if (retlen)
		*retlen = 0;
	if (!sram)
		return -ENODEV;
	mutex_lock(&sram->lock);
	if (!sram->live)
		ret = -ENODEV;
	else if (!retlen)
		ret = -EINVAL;
	else
		ret = f3rp70_sram_user_area_partition_offset(to, length, &user_offset);
	if (!ret)
		ret = f3rp70_sram_user_area_write(&sram->user_area_io, user_offset, length, retlen,
						  buffer);
	if (ret && retlen)
		*retlen = 0;
	mutex_unlock(&sram->lock);
	return ret;
}

static int f3rp70_sram_mtd_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	struct f3rp70_sram *sram = f3rp70_sram_mtd_find_owner(mtd);
	s64 user_offset = 0;
	int ret;

	if (!sram)
		return -ENODEV;
	if (!instr || instr->addr > F3RP70_SRAM_USER_AREA_SIZE ||
	    instr->len > F3RP70_SRAM_USER_AREA_SIZE)
		return -EINVAL;

	mutex_lock(&sram->lock);
	if (!sram->live) {
		ret = -ENODEV;
	} else {
		ret = f3rp70_sram_user_area_partition_offset(instr->addr, instr->len,
							     &user_offset);
		if (!ret)
			ret = f3rp70_sram_user_area_erase(&sram->user_area_io, user_offset,
							  instr->len);
	}
	mutex_unlock(&sram->lock);
	if (!ret)
		instr->fail_addr = MTD_FAIL_ADDR_UNKNOWN;
	return ret;
}

void __f3rp70_sram_mtd_init_info(struct f3rp70_sram *sram, struct platform_device *pdev)
{
	sram->mtd.name = dev_name(&pdev->dev);
	sram->mtd.type = MTD_RAM;
	sram->mtd.flags = MTD_CAP_RAM;
	sram->mtd.size = F3RP70_SRAM_TOTAL_SIZE;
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

int __f3rp70_sram_mtd_register(struct f3rp70_sram *sram,
			       const struct mtd_partition *partition)
{
	return mtd_device_parse_register(&sram->mtd,
					 f3rp70_sram_mtd_part_probe_types, NULL,
					 partition, 1);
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
