/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3DEV_UAPI_H
#define F3RP70_M3DEV_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* 4.14-compatible /dev/m3dev ioctl ABI. Do not change layout or numbers. */
#define F3RP70_M3DEV_MAGIC		'p'

/*
 * Legacy 4.14 m3dev.h positive error codes (negated when returned by ioctl
 * and kernel APIs):
 *   392: S_m3dev_INVALID_NUMBER, 393: S_m3dev_DEVICE_NOT_FOUND,
 *   396: S_m3dev_BOUNDARY_ERROR, 397: S_m3dev_INVALID_FUNC,
 *   398: S_m3dev_INTERNAL_ERROR
 */
#define F3RP70_M3DEV_ERR_BASE		384
#define F3RP70_M3DEV_ERR_INVALID_NUMBER	(F3RP70_M3DEV_ERR_BASE + 8)  /* 392 */
#define F3RP70_M3DEV_ERR_NO_DEVICE	(F3RP70_M3DEV_ERR_BASE + 9)  /* 393 */
#define F3RP70_M3DEV_ERR_BOUNDARY	(F3RP70_M3DEV_ERR_BASE + 12) /* 396 */
#define F3RP70_M3DEV_ERR_INVALID_FUNC	(F3RP70_M3DEV_ERR_BASE + 13) /* 397 */
#define F3RP70_M3DEV_ERR_INTERNAL	(F3RP70_M3DEV_ERR_BASE + 14) /* 398 */

#define F3RP70_M3DEV_LINK_SYSTEMS	8U

#define F3RP70_M3DEV_LOC_RAM		0U
#define F3RP70_M3DEV_LOC_SHARED		1U
#define F3RP70_M3DEV_LOC_SRAM		2U

struct m3dev_intnl_set_config {
	__u32 location;
	__u32 relay_size;
	__u32 register_size;
};

struct m3dev_intnl_get_config {
	__u32 relay_address;
	__u32 relay_size;
	__u32 register_address;
	__u32 register_size;
};

/*
 * ARM32-native ABI matching 4.14 m3dev.h: buf is a direct user pointer so
 * legacy ARM32 C callers pass buffers without casts.
 */
struct m3dev_data {
	__s32 no;
	__s32 num;
	void *buf;
};

struct m3dev_com_data_config {
	__u16 relay_count[4];
	__u16 register_count[4];
};

struct m3dev_com_config {
	struct m3dev_com_data_config com;
	struct m3dev_com_data_config ext_com;
};

struct m3dev_link_config {
	__u16 relay_count[F3RP70_M3DEV_LINK_SYSTEMS];
	__u16 register_count[F3RP70_M3DEV_LINK_SYSTEMS];
};

#define M3DEV_SET_INTNL_CONFIG		_IOW(F3RP70_M3DEV_MAGIC, 0xA1, \
					     struct m3dev_intnl_set_config)
#define M3DEV_GET_INTNL_CONFIG		_IOR(F3RP70_M3DEV_MAGIC, 0xA2, \
					     struct m3dev_intnl_get_config)
#define M3DEV_READ_INTNL_REL		_IOR(F3RP70_M3DEV_MAGIC, 0xA3, \
					     struct m3dev_data)
#define M3DEV_READ_INTNL_REL_B		_IOR(F3RP70_M3DEV_MAGIC, 0xA4, \
					     struct m3dev_data)
#define M3DEV_READ_INTNL_REG		_IOR(F3RP70_M3DEV_MAGIC, 0xA5, \
					     struct m3dev_data)
#define M3DEV_WRITE_INTNL_REL		_IOW(F3RP70_M3DEV_MAGIC, 0xA6, \
					     struct m3dev_data)
#define M3DEV_WRITE_INTNL_REL_B		_IOW(F3RP70_M3DEV_MAGIC, 0xA7, \
					     struct m3dev_data)
#define M3DEV_WRITE_INTNL_REG		_IOW(F3RP70_M3DEV_MAGIC, 0xA8, \
					     struct m3dev_data)
#define M3DEV_SET_COM_CONFIG		_IOW(F3RP70_M3DEV_MAGIC, 0xA9, \
					     struct m3dev_com_config)
#define M3DEV_GET_COM_CONFIG		_IOR(F3RP70_M3DEV_MAGIC, 0xAA, \
					     struct m3dev_com_config)
#define M3DEV_READ_COM_REL		_IOR(F3RP70_M3DEV_MAGIC, 0xAB, \
					     struct m3dev_data)
#define M3DEV_READ_COM_REL_B		_IOR(F3RP70_M3DEV_MAGIC, 0xAC, \
					     struct m3dev_data)
#define M3DEV_READ_COM_REG		_IOR(F3RP70_M3DEV_MAGIC, 0xAD, \
					     struct m3dev_data)
#define M3DEV_WRITE_COM_REL		_IOW(F3RP70_M3DEV_MAGIC, 0xAE, \
					     struct m3dev_data)
#define M3DEV_WRITE_COM_REL_B		_IOW(F3RP70_M3DEV_MAGIC, 0xAF, \
					     struct m3dev_data)
#define M3DEV_WRITE_COM_REG		_IOW(F3RP70_M3DEV_MAGIC, 0xB0, \
					     struct m3dev_data)
#define M3DEV_SET_LINK_CONFIG		_IOW(F3RP70_M3DEV_MAGIC, 0xB1, \
					     struct m3dev_link_config)
#define M3DEV_GET_LINK_CONFIG		_IOR(F3RP70_M3DEV_MAGIC, 0xB2, \
					     struct m3dev_link_config)
#define M3DEV_READ_LINK_REL		_IOR(F3RP70_M3DEV_MAGIC, 0xB3, \
					     struct m3dev_data)
#define M3DEV_READ_LINK_REL_B		_IOR(F3RP70_M3DEV_MAGIC, 0xB4, \
					     struct m3dev_data)
#define M3DEV_READ_LINK_REG		_IOR(F3RP70_M3DEV_MAGIC, 0xB5, \
					     struct m3dev_data)
#define M3DEV_WRITE_LINK_REL		_IOW(F3RP70_M3DEV_MAGIC, 0xB6, \
					     struct m3dev_data)
#define M3DEV_WRITE_LINK_REL_B		_IOW(F3RP70_M3DEV_MAGIC, 0xB7, \
					     struct m3dev_data)
#define M3DEV_WRITE_LINK_REG		_IOW(F3RP70_M3DEV_MAGIC, 0xB8, \
					     struct m3dev_data)

#endif
