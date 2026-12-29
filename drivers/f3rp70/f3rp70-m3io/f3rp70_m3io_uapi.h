/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3IO_UAPI_H
#define F3RP70_M3IO_UAPI_H

#include <linux/ioctl.h>
#include <linux/types.h>

#define F3RP70_M3IO_MAGIC		'M'

/*
 * Legacy 4.14 /dev/m3io error codes (m3io.h / m3lib.h).
 * Kernel APIs and ioctl() return the negated value (-F3RP70_M3IO_ERR_*).
 *   257: S_m3io_MODULE_NOT_FOUND, 258: S_m3io_INVALID_UNIT,
 *   259: S_m3io_INVALID_SLOT, 260: S_m3io_INVALID_NUMBER,
 *   261: S_m3io_INVALID_FUNC, 262: S_m3io_INVALID_MODULE,
 *   263: S_m3io_DMA_ERROR
 */
#define F3RP70_M3IO_ERR_BASE		256
#define F3RP70_M3IO_ERR_NO_MODULE	(F3RP70_M3IO_ERR_BASE + 1)  /* 257 */
#define F3RP70_M3IO_ERR_BAD_UNIT	(F3RP70_M3IO_ERR_BASE + 2)  /* 258 */
#define F3RP70_M3IO_ERR_BAD_SLOT	(F3RP70_M3IO_ERR_BASE + 3)  /* 259 */
#define F3RP70_M3IO_ERR_BAD_PARAM	(F3RP70_M3IO_ERR_BASE + 4)  /* 260 */
#define F3RP70_M3IO_ERR_BAD_IOCTL	(F3RP70_M3IO_ERR_BASE + 5)  /* 261 */
#define F3RP70_M3IO_ERR_INVALID_MODULE	(F3RP70_M3IO_ERR_BASE + 6)  /* 262 */
#define F3RP70_M3IO_ERR_DMA_ERROR	(F3RP70_M3IO_ERR_BASE + 7)  /* 263 */

#define F3RP70_M3IO_IRQ_MASK_WORDS	4U
#define F3RP70_M3IO_MODE_MAX_WORDS	8U
#define F3RP70_M3IO_SLOTS		16U
#define F3RP70_M3IO_MOD_NAME_LEN	4U
#define F3RP70_M3IO_OUTPUT_MAX_BLOCKS	4U

/* 4.14-compatible /dev/m3io ioctl ABI. Do not change layout or numbers. */
struct m3io_notify_irq {
	__u16 unit;
	__u16 slot;
	union {
		__u32 channel;
		__u16 mask[F3RP70_M3IO_IRQ_MASK_WORDS];
	} data;
	__s32 qid;
};

struct m3io_notify_mode {
	__u16 unit;
	__u16 slot;
	__u16 first;
	__u16 words;
	__u16 data[F3RP70_M3IO_MODE_MAX_WORDS];
};

struct m3io_module_address_member {
	__u32 start;
	__u16 data_offset;
	__u16 data_bytes;
	__u16 input_offset;
	__u16 input_bytes;
	__u16 output_offset;
	__u16 output_bytes;
	__u16 input_register_offset;
	__u16 input_register_bytes;
	__u16 output_register_offset;
	__u16 output_register_bytes;
	__u16 mode_offset;
	__u16 mode_bytes;
	__u16 mask_offset;
	__u16 mask_bytes;
	__u16 status_offset;
	__u16 status_bytes;
};

struct m3io_module_address {
	__u16 unit;
	__u16 padding;
	struct m3io_module_address_member members[F3RP70_M3IO_SLOTS];
};

struct m3io_module_id {
	__u16 unit;
	char names[F3RP70_M3IO_SLOTS][F3RP70_M3IO_MOD_NAME_LEN];
};

struct m3io_module_information {
	__u16 unit;
	__u16 slot;
	__u16 enabled;
	__u16 padding;
	char name[F3RP70_M3IO_MOD_NAME_LEN];
	__u16 bytes;
	__u16 input_bits;
	__u16 output_bits;
	__u16 register_words;
};

struct m3io_input_point {
	__u16 unit;
	__u16 slot;
	__u16 position;
	__u16 data;
};

struct m3io_output {
	__u16 unit;
	__u16 slot;
	__u16 position;
	__u16 words;
	struct {
		__u16 data;
		__u16 mask;
	} blocks[F3RP70_M3IO_OUTPUT_MAX_BLOCKS];
};

struct m3io_register {
	__u16 unit;
	__u16 slot;
	__u16 first;
	__u16 count;
	__u32 buf_ptr;
	__u32 reserved[3];
};

#define M3IO_DATA_BUF_BYTES		16U

/* 4.14 M3IO_ACCESS_REG inline-buffer form (24 bytes on ARM32). */
struct m3io_data {
	__u16 unit;
	__u16 slot;
	__u16 first;
	__u16 count;
	union {
		__u8 bdata[M3IO_DATA_BUF_BYTES];
		__u16 wdata[M3IO_DATA_BUF_BYTES / sizeof(__u16)];
		__u32 ldata[M3IO_DATA_BUF_BYTES / sizeof(__u32)];
	} u;
};

/* 4.14 M3IO_DMA_PARAM (24 bytes on ARM32). */
struct m3io_dma_param {
	__s32 ch;
	__u32 mem;
	__u32 io;
	__u32 count;
	__u16 unit;
	__u16 slot;
	__u32 offset;
};

/* 4.14 MEM_ACS_INFO (12 bytes on ARM32). */
struct m3io_mem_access {
	__u32 offset;
	__u32 size;
	__u32 buf_ptr;
};

#define M3IO_READ_OUTPUT		_IOR(F3RP70_M3IO_MAGIC, 1, struct m3io_output)
#define M3IO_WRITE_OUTPUT		_IOW(F3RP70_M3IO_MAGIC, 2, struct m3io_output)
#define M3IO_READ_INPUT			_IOR(F3RP70_M3IO_MAGIC, 3, struct m3io_notify_mode)
#define M3IO_WRITE_OUTPUT_POINT		_IOW(F3RP70_M3IO_MAGIC, 4, struct m3io_input_point)
#define M3IO_READ_INPUT_POINT		_IOR(F3RP70_M3IO_MAGIC, 5, struct m3io_input_point)

#define M3IO_READ_DATA			_IOR(F3RP70_M3IO_MAGIC, 10, struct m3io_data)
#define M3IO_WRITE_DATA			_IOW(F3RP70_M3IO_MAGIC, 11, struct m3io_data)
#define M3IO_READ_DATA_L		_IOR(F3RP70_M3IO_MAGIC, 12, struct m3io_data)
#define M3IO_WRITE_DATA_L		_IOW(F3RP70_M3IO_MAGIC, 13, struct m3io_data)
#define M3IO_READ_DATA_B		_IOR(F3RP70_M3IO_MAGIC, 14, struct m3io_data)
#define M3IO_WRITE_DATA_B		_IOW(F3RP70_M3IO_MAGIC, 15, struct m3io_data)

#define M3IO_NOTIFY_ENABLE		_IOW(F3RP70_M3IO_MAGIC, 21, struct m3io_notify_irq)
#define M3IO_NOTIFY_DISABLE		_IOW(F3RP70_M3IO_MAGIC, 22, struct m3io_notify_irq)
#define M3IO_NOTIFY_MASK		_IOW(F3RP70_M3IO_MAGIC, 23, struct m3io_notify_irq)
#define M3IO_NOTIFY_READ_MODE		_IOR(F3RP70_M3IO_MAGIC, 31, struct m3io_notify_mode)
#define M3IO_NOTIFY_WRITE_MODE		_IOW(F3RP70_M3IO_MAGIC, 32, struct m3io_notify_mode)

#define M3IO_READ_DMA_WORD		_IOR(F3RP70_M3IO_MAGIC, 71, struct m3io_dma_param)
#define M3IO_WRITE_DMA_WORD		_IOW(F3RP70_M3IO_MAGIC, 72, struct m3io_dma_param)
#define M3IO_READ_DMA_LONG		_IOR(F3RP70_M3IO_MAGIC, 73, struct m3io_dma_param)
#define M3IO_WRITE_DMA_LONG		_IOW(F3RP70_M3IO_MAGIC, 74, struct m3io_dma_param)
#define M3IO_CHECK_DMA			_IOR(F3RP70_M3IO_MAGIC, 75, __s32)

#define M3IO_READ_REGISTER		_IOR(F3RP70_M3IO_MAGIC, 90, struct m3io_register)
#define M3IO_WRITE_REGISTER		_IOW(F3RP70_M3IO_MAGIC, 91, struct m3io_register)
#define M3IO_READ_REGISTER_L		_IOR(F3RP70_M3IO_MAGIC, 92, struct m3io_register)
#define M3IO_WRITE_REGISTER_L		_IOW(F3RP70_M3IO_MAGIC, 93, struct m3io_register)
#define M3IO_READ_REGISTER_B		_IOR(F3RP70_M3IO_MAGIC, 94, struct m3io_register)
#define M3IO_WRITE_REGISTER_B		_IOW(F3RP70_M3IO_MAGIC, 95, struct m3io_register)

#define M3IO_GET_MODULE_ADDRESS		_IOR(F3RP70_M3IO_MAGIC, 113, struct m3io_module_address)
#define M3IO_GET_MODULE_ID		_IOR(F3RP70_M3IO_MAGIC, 114, struct m3io_module_id)
#define M3IO_GET_MODULE_INFORMATION	_IOR(F3RP70_M3IO_MAGIC, 120, struct m3io_module_information)

#define M3IO_STORE_SRAM			_IOR(F3RP70_M3IO_MAGIC, 142, __u32)
#define M3IO_RESTORE_SRAM		_IOW(F3RP70_M3IO_MAGIC, 143, __u32)

/*
 * Legacy 4.14 shares nr 142/143 with STORE/RESTORE_SRAM; distinct encoded
 * sizes (12 vs 4 bytes) produce distinct ioctl command values.
 */
#define M3IO_READ_DPRAM_AREA		_IOR(F3RP70_M3IO_MAGIC, 142, struct m3io_mem_access)
#define M3IO_WRITE_DPRAM_AREA		_IOW(F3RP70_M3IO_MAGIC, 143, struct m3io_mem_access)

/* Legacy 4.14 m3io.h C source compatibility aliases. */
#define M3IO_READ_OUTRELAY		M3IO_READ_OUTPUT
#define M3IO_WRITE_OUTRELAY		M3IO_WRITE_OUTPUT
#define M3IO_READ_INRELAY		M3IO_READ_INPUT
#define M3IO_WRITE_OUTRELAY_POINT	M3IO_WRITE_OUTPUT_POINT
#define M3IO_READ_INRELAY_POINT		M3IO_READ_INPUT_POINT
#define M3IO_ENABLE_INTER		M3IO_NOTIFY_ENABLE
#define M3IO_DISABLE_INTER		M3IO_NOTIFY_DISABLE
#define M3IO_MASK_INTER			M3IO_NOTIFY_MASK
#define M3IO_READ_MODE			M3IO_NOTIFY_READ_MODE
#define M3IO_WRITE_MODE			M3IO_NOTIFY_WRITE_MODE
#define M3IO_READ_REG			M3IO_READ_REGISTER
#define M3IO_WRITE_REG			M3IO_WRITE_REGISTER
#define M3IO_READ_REG_L			M3IO_READ_REGISTER_L
#define M3IO_WRITE_REG_L		M3IO_WRITE_REGISTER_L
#define M3IO_READ_REG_B			M3IO_READ_REGISTER_B
#define M3IO_WRITE_REG_B		M3IO_WRITE_REGISTER_B
#define M3IO_READ_MODULE_ADDR		M3IO_GET_MODULE_ADDRESS
#define M3IO_READ_MODULE_ID		M3IO_GET_MODULE_ID
#define M3IO_GET_MODULE_INFO		M3IO_GET_MODULE_INFORMATION
#define STORE_SRAM			M3IO_STORE_SRAM
#define RESTORE_SRAM			M3IO_RESTORE_SRAM
#define READ_DPRAM_AREA			M3IO_READ_DPRAM_AREA
#define WRITE_DPRAM_AREA		M3IO_WRITE_DPRAM_AREA

/* SysV IPC message payload sent via msgrcv() for I/O interrupt notifications. */
#define F3RP70_M3IO_MSGTYPE		1L

struct f3rp70_m3io_irq_message {
	__s32 unit;
	__s32 slot;
	__s32 channel;
};

#endif
