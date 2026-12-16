/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_PHY_DUMP_UAPI_H
#define F3RP70_PHY_DUMP_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

#define F3RP70_PHY_DUMP_DEVICE			"/dev/f3rp70-phy-dump"
#define F3RP70_PHY_DUMP_IFNAME_SIZE		16U
#define F3RP70_PHY_DUMP_BUS_ID_SIZE		32U
#define F3RP70_PHY_DUMP_DRIVER_SIZE		80U
#define F3RP70_PHY_DUMP_PHY_ADDR_ETH0		3U
#define F3RP70_PHY_DUMP_PHY_ADDR_ETH1		7U
#define F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH0	30U
#define F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH1	31U
/* Xilinx gmii-to-rgmii-1.0 converter control register (C22 reg 0x10). */
#define F3RP70_PHY_DUMP_CONVERTER_REG		0x10U
#define F3RP70_PHY_DUMP_MMD_VALUE_COUNT		7U
#define F3RP70_PHY_DUMP_KSZ9031_ID		0x00221620U
#define F3RP70_PHY_DUMP_KSZ9031_ID_MASK		0x00fffff0U

/*
 * Single source of truth for the 7 read-only KSZ9031 MMD registers shared by
 * the kernel driver (f3rp70_phy_dump_mmd.c) and CLI (f3rp70_phy_dump_args.c):
 *   00:03 / 00:04  AN FLP Burst Transmit LO / HI (8 ms vs 16 ms FLP timing)
 *   02:04 / 02:05  RGMII Control Signal / RX Data Pad Skew
 *   02:06 / 02:08  RGMII TX Data / Clock Pad Skew
 *   1c:23          EDPD Control (Energy Detect Power-Down state)
 */
#define F3RP70_PHY_DUMP_MMD_ALLOWLIST_INIT \
	{ \
		{ .devad = 0x00, .reg = 0x03 }, \
		{ .devad = 0x00, .reg = 0x04 }, \
		{ .devad = 0x02, .reg = 0x04 }, \
		{ .devad = 0x02, .reg = 0x05 }, \
		{ .devad = 0x02, .reg = 0x06 }, \
		{ .devad = 0x02, .reg = 0x08 }, \
		{ .devad = 0x1c, .reg = 0x23 }, \
	}

/*
 * Zero-init input contract: callers MUST zero-initialize both ioctl request
 * structs before filling input fields (ifindex, optional phy_addr/phy_id).
 * The kernel rejects non-zero reserved or output fields with -EINVAL so future
 * ABI extensions stay backwards-compatible.
 */

struct f3rp70_phy_dump_mmd_entry {
	__u8 devad;
	__u8 reserved;
	__u16 reg;
	__u16 value;
	__u16 reserved2;
};

struct f3rp70_phy_dump_mmd_read {
	__u32 ifindex;
	__u32 phy_addr;
	__u32 phy_id;
	__u32 reserved;
	__u64 start_boottime_ns;
	__u64 end_boottime_ns;
	char ifname[F3RP70_PHY_DUMP_IFNAME_SIZE];
	char bus_id[F3RP70_PHY_DUMP_BUS_ID_SIZE];
	char driver[F3RP70_PHY_DUMP_DRIVER_SIZE];
	struct f3rp70_phy_dump_mmd_entry values[F3RP70_PHY_DUMP_MMD_VALUE_COUNT];
};

struct f3rp70_phy_dump_converter_read {
	__u32 ifindex;
	__u32 phy_addr;
	__u32 converter_addr;
	__u16 value;
	__u16 reserved;
	char bus_id[F3RP70_PHY_DUMP_BUS_ID_SIZE];
};

#define F3RP70_PHY_DUMP_MAGIC			'Y'
#define F3RP70_PHY_DUMP_IOC_MMD_READ \
	_IOWR(F3RP70_PHY_DUMP_MAGIC, 0x01, struct f3rp70_phy_dump_mmd_read)
#define F3RP70_PHY_DUMP_IOC_CONVERTER_READ \
	_IOWR(F3RP70_PHY_DUMP_MAGIC, 0x02, struct f3rp70_phy_dump_converter_read)

#endif
