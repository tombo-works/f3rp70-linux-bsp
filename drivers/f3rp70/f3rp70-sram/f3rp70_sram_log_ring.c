// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#include "f3rp70_sram_log_ring.h"

#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

#define F3RP70_SRAM_LOG_STX		0x02U
#define F3RP70_SRAM_LOG_ETX		0x03U
#define F3RP70_SRAM_LOG_FILL		0xffU
#define F3RP70_SRAM_LOG_ASCII_MIN	0x20U
#define F3RP70_SRAM_LOG_ASCII_MAX	0x7eU
#define F3RP70_SRAM_LOG_FRAME_OVERHEAD	2U
#define F3RP70_SRAM_LOG_MAX_RECORD_LEN	256U

static bool f3rp70_sram_log_ring_io_valid(const struct f3rp70_sram_log_io *io)
{
	return io && io->read && io->write && io->fill;
}

static u32 f3rp70_sram_log_ring_read_pos(const struct f3rp70_sram_log_io *io)
{
	u32 pos = 0;
	unsigned int i;

	for (i = 0; i < sizeof(pos); i++)
		pos |= (u32)io->read(io->context, i) << (i * 8);

	return pos;
}

static void f3rp70_sram_log_ring_write_pos(const struct f3rp70_sram_log_io *io,
					   u32 pos)
{
	unsigned int i;

	for (i = 0; i < sizeof(pos); i++)
		io->write(io->context, i, (pos >> (i * 8)) & 0xff);
}

int f3rp70_sram_log_ring_clear(const struct f3rp70_sram_log_io *io)
{
	if (!f3rp70_sram_log_ring_io_valid(io))
		return -EINVAL;

	/*
	 * 4.14 m3tbl_log header layout: bytes 0x00..0x03 store the LE write
	 * cursor and bytes 0x04..0x3f stay filled with 0xff as validity marker.
	 */
	io->fill(io->context, 0, F3RP70_SRAM_LOG_FILL,
		 F3RP70_SRAM_LOG_AREA_SIZE);
	f3rp70_sram_log_ring_write_pos(io, 0);
	return 0;
}

int f3rp70_sram_log_ring_init(const struct f3rp70_sram_log_io *io)
{
	u32 pos;
	size_t i;

	if (!f3rp70_sram_log_ring_io_valid(io))
		return -EINVAL;

	pos = f3rp70_sram_log_ring_read_pos(io);
	if (pos < F3RP70_SRAM_LOG_DATA_SIZE) {
		for (i = sizeof(pos); i < F3RP70_SRAM_LOG_METADATA_SIZE; i++) {
			if (io->read(io->context, i) != F3RP70_SRAM_LOG_FILL)
				break;
		}
		if (i == F3RP70_SRAM_LOG_METADATA_SIZE)
			return 0;
	}

	return f3rp70_sram_log_ring_clear(io);
}

int f3rp70_sram_log_ring_add(const struct f3rp70_sram_log_io *io,
			     const char message[F3RP70_SRAM_LOG_MESSAGE_SIZE],
			     const char *timestamp, size_t timestamp_length)
{
	u8 record[F3RP70_SRAM_LOG_FRAME_OVERHEAD +
		  F3RP70_SRAM_LOG_TIMESTAMP_MAX +
		  F3RP70_SRAM_LOG_MESSAGE_SIZE];
	u32 pos;
	size_t count = 0;
	size_t i;

	if (!f3rp70_sram_log_ring_io_valid(io) || !message || !timestamp ||
	    !timestamp_length ||
	    timestamp_length > F3RP70_SRAM_LOG_TIMESTAMP_MAX)
		return -EINVAL;

	if ((u8)message[0] < F3RP70_SRAM_LOG_ASCII_MIN ||
	    (u8)message[0] > F3RP70_SRAM_LOG_ASCII_MAX)
		return -EINVAL;

	record[count++] = F3RP70_SRAM_LOG_STX;
	for (i = 0; i < timestamp_length; i++)
		record[count++] = timestamp[i];
	for (i = 0; i < F3RP70_SRAM_LOG_MESSAGE_SIZE; i++) {
		u8 ch = message[i];

		if (ch < F3RP70_SRAM_LOG_ASCII_MIN ||
		    ch > F3RP70_SRAM_LOG_ASCII_MAX)
			break;
		record[count++] = ch;
	}
	record[count++] = F3RP70_SRAM_LOG_ETX;

	pos = f3rp70_sram_log_ring_read_pos(io);
	if (pos >= F3RP70_SRAM_LOG_DATA_SIZE)
		return -EINVAL;

	/*
	 * Keep the stored write cursor strictly below F3RP70_SRAM_LOG_DATA_SIZE
	 * (invariant checked by init/add/render), matching 4.14 wrap semantics.
	 * Commit order: write record payload (and wrap tail fill) before
	 * advancing pos so a sudden power loss or watchdog reset mid-write
	 * leaves pos pointing at the previous intact record.
	 */
	if (pos + count < F3RP70_SRAM_LOG_DATA_SIZE) {
		for (i = 0; i < count; i++)
			io->write(io->context,
				  F3RP70_SRAM_LOG_METADATA_SIZE + pos + i,
				  record[i]);
		f3rp70_sram_log_ring_write_pos(io, pos + count);
	} else {
		io->fill(io->context, F3RP70_SRAM_LOG_METADATA_SIZE + pos,
			 F3RP70_SRAM_LOG_FILL,
			 F3RP70_SRAM_LOG_DATA_SIZE - pos);
		for (i = 0; i < count; i++)
			io->write(io->context, F3RP70_SRAM_LOG_METADATA_SIZE + i,
				  record[i]);
		f3rp70_sram_log_ring_write_pos(io, count);
	}

	return 0;
}

static int f3rp70_sram_log_ring_append(char *buffer, size_t capacity,
				       size_t *written, u8 value)
{
	if (*written >= capacity)
		return -ENOSPC;

	buffer[(*written)++] = value;
	return 0;
}

static int f3rp70_sram_log_ring_render_reverse(const u8 *snapshot, int start,
					       int end, char *buffer,
					       size_t capacity, size_t *written,
					       unsigned int *count)
{
	int i;

	for (i = start; i >= end; i--) {
		unsigned int j;
		u8 value;
		int ret;

		/*
		 * Stop scanning once we hit an unwritten 0xff region or corrupt
		 * span longer than any valid framed record (max ~162 bytes).
		 */
		if (*count >= F3RP70_SRAM_LOG_MAX_RECORD_LEN)
			break;

		value = snapshot[F3RP70_SRAM_LOG_METADATA_SIZE + i];
		if (value == F3RP70_SRAM_LOG_STX) {
			for (j = 0; j < *count; j++) {
				size_t offset = F3RP70_SRAM_LOG_METADATA_SIZE +
						i + 1 + j;
				u8 ch;

				if (offset >= F3RP70_SRAM_LOG_AREA_SIZE)
					break;
				ch = snapshot[offset];
				if (!ch)
					break;
				ret = f3rp70_sram_log_ring_append(buffer,
								  capacity,
								  written, ch);
				if (ret)
					return ret;
			}
			ret = f3rp70_sram_log_ring_append(buffer, capacity,
							  written, '\n');
			if (ret)
				return ret;
			/* Reset so the record length does not carry into tail padding. */
			*count = 0;
		} else if (value == F3RP70_SRAM_LOG_ETX) {
			*count = 0;
		} else {
			(*count)++;
		}
	}

	return 0;
}

static u32 f3rp70_sram_log_ring_read_snapshot_pos(const u8 *snapshot)
{
	return snapshot[0] | ((u32)snapshot[1] << 8) |
	       ((u32)snapshot[2] << 16) | ((u32)snapshot[3] << 24);
}

int f3rp70_sram_log_ring_render(const u8 *snapshot, char *buffer,
				size_t capacity, size_t *written)
{
	u32 pos;
	unsigned int count = 0;
	int ret;

	if (written)
		*written = 0;
	if (!snapshot || !buffer || !written)
		return -EINVAL;

	pos = f3rp70_sram_log_ring_read_snapshot_pos(snapshot);
	if (pos >= F3RP70_SRAM_LOG_DATA_SIZE)
		return -EINVAL;

	ret = f3rp70_sram_log_ring_render_reverse(snapshot, (int)pos - 1, 0,
						  buffer, capacity, written,
						  &count);
	if (ret)
		return ret;

	count = 0;
	return f3rp70_sram_log_ring_render_reverse(snapshot,
						   F3RP70_SRAM_LOG_DATA_SIZE - 1,
						   pos, buffer, capacity,
						   written, &count);
}
