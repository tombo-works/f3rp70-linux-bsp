// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

#include "f3rp70_sram_user_area.h"

int f3rp70_sram_user_area_partition_offset(s64 master_offset, size_t length,
					   s64 *user_offset)
{
	if (!user_offset ||
	    master_offset < (s64)F3RP70_SRAM_USER_AREA_OFFSET ||
	    master_offset > (s64)F3RP70_SRAM_USER_AREA_SIZE)
		return -EINVAL;
	if (length > (size_t)(F3RP70_SRAM_USER_AREA_SIZE - (u64)master_offset))
		return -EINVAL;

	*user_offset = master_offset - F3RP70_SRAM_USER_AREA_OFFSET;
	return 0;
}

static int f3rp70_sram_user_area_validate(const struct f3rp70_sram_user_area_io *io,
					  s64 offset, size_t length)
{
	if (!io || offset < 0 || offset > F3RP70_SRAM_USER_AREA_SIZE ||
	    length > (size_t)(F3RP70_SRAM_USER_AREA_SIZE - (u64)offset))
		return -EINVAL;

	return 0;
}

int f3rp70_sram_user_area_read(const struct f3rp70_sram_user_area_io *io,
			       s64 offset, size_t length, size_t *retlen,
			       u8 *buffer)
{
	int ret;

	if (!retlen)
		return -EINVAL;
	*retlen = 0;
	ret = f3rp70_sram_user_area_validate(io, offset, length);
	if (ret)
		return ret;
	if (!io->read || (length && !buffer))
		return -EINVAL;
	if (!length)
		return 0;

	ret = io->read(io->context, (u64)offset, length, buffer);
	if (!ret)
		*retlen = length;

	return ret;
}

int f3rp70_sram_user_area_write(const struct f3rp70_sram_user_area_io *io,
				s64 offset, size_t length, size_t *retlen,
				const u8 *buffer)
{
	int ret;

	if (!retlen)
		return -EINVAL;
	*retlen = 0;
	ret = f3rp70_sram_user_area_validate(io, offset, length);
	if (ret)
		return ret;
	if (!io->write || (length && !buffer))
		return -EINVAL;
	if (!length)
		return 0;

	ret = io->write(io->context, (u64)offset, length, buffer);
	if (!ret)
		*retlen = length;

	return ret;
}

int f3rp70_sram_user_area_erase(const struct f3rp70_sram_user_area_io *io,
				s64 offset, size_t length)
{
	int ret;

	ret = f3rp70_sram_user_area_validate(io, offset, length);
	if (ret)
		return ret;
	if (!io->erase)
		return -EINVAL;
	if (!length)
		return 0;

	return io->erase(io->context, (u64)offset, length);
}
