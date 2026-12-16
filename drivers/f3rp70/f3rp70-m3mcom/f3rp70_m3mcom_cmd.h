/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_M3MCOM_CMD_H
#define F3RP70_M3MCOM_CMD_H

#ifdef __KERNEL__
#include <linux/array_size.h>
#include <linux/build_bug.h>
#include <linux/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

#ifndef F3RP70_HOST_TYPES_DEFINED
#define F3RP70_HOST_TYPES_DEFINED
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#endif

/* Polling table constants (4.14 f3rp7x_mcom.h). */
#define F3RP70_M3MCOM_POLL_MAX		10U
#define F3RP70_M3MCOM_TARGET_MEM	0x0011U
#define F3RP70_M3MCOM_TARGET_IO		0x0022U
#define F3RP70_M3MCOM_TYP_PLNK		0x0010U
#define F3RP70_M3MCOM_TYP_CPU_MASK	0xf000U
#define F3RP70_M3MCOM_TYP_CPU		0x8000U
#define F3RP70_M3MCOM_CACTL_WORDS	12U

/* CCA / PC-Link handshake flag words. */
#define F3RP70_M3MCOM_MLNK_REQ_MASK	0xff00U
#define F3RP70_M3MCOM_MLNK_END		0x0001U
#define F3RP70_M3MCOM_MLNK_RES		0x0100U

/* M-command wire frame geometry (1024-byte CCA slot buffer). */
#define F3RP70_M3MCOM_FRAME_MAX		1024U
#define F3RP70_M3MCOM_REQ_HDR_BYTES	18U
#define F3RP70_M3MCOM_RES_HDR_BYTES	20U
#define F3RP70_M3MCOM_ERR_CODE_BYTES	(F3RP70_M3MCOM_RES_HDR_BYTES - \
					 F3RP70_M3MCOM_REQ_HDR_BYTES)
#define F3RP70_M3MCOM_REQ_HDR_TAIL	(F3RP70_M3MCOM_RES_HDR_BYTES - \
					 F3RP70_M3MCOM_REQ_HDR_BYTES)
#define F3RP70_M3MCOM_WORD_BYTES	2U
#define F3RP70_M3MCOM_LONG_BYTES	4U
#define F3RP70_M3MCOM_DEV_RW_HDR_BYTES	10U

/* Shared RTC year/time conversion constants used by cmd.c and ops.c. */
#define F3RP70_M3MCOM_RTC_BASE_YEAR	2000
#define F3RP70_M3MCOM_TM_BASE_YEAR	1900
#define F3RP70_M3MCOM_RTC_YEAR_MOD	100
#define F3RP70_M3MCOM_SECS_PER_MIN	60
#define F3RP70_M3MCOM_REQ_DATA_MAX	(F3RP70_M3MCOM_FRAME_MAX - \
					 F3RP70_M3MCOM_REQ_HDR_BYTES)

/* M-command main and sub function codes (4.14 f3rp7x_mcom.c mcmdFuncTable). */
enum f3rp70_m3mcom_main_code {
	F3RP70_M3MCOM_MAIN_SYS = 0x01,
	F3RP70_M3MCOM_MAIN_RTC = 0x02,
	F3RP70_M3MCOM_MAIN_PRG = 0x03,
	F3RP70_M3MCOM_MAIN_IO = 0x05,
	F3RP70_M3MCOM_MAIN_CFG = 0x08,
	F3RP70_M3MCOM_MAIN_INIT = 0x20,
	F3RP70_M3MCOM_MAIN_DEV = 0x26,
	F3RP70_M3MCOM_MAIN_FORCE = 0x31,
};

enum f3rp70_m3mcom_sub_sys {
	F3RP70_M3MCOM_SUB_SYS_STATUS = 0x01,
	F3RP70_M3MCOM_SUB_SYS_INFO = 0x02,
	F3RP70_M3MCOM_SUB_SYS_MOD_INFO = 0x03,
	F3RP70_M3MCOM_SUB_SYS_ERR_FACTOR = 0x04,
	F3RP70_M3MCOM_SUB_SYS_ALM_FACTOR = 0x05,
};

enum f3rp70_m3mcom_sub_rtc {
	F3RP70_M3MCOM_SUB_RTC_READ = 0x01,
	F3RP70_M3MCOM_SUB_RTC_WRITE = 0x02,
	F3RP70_M3MCOM_SUB_RTC_ASCII_READ = 0x11,
	F3RP70_M3MCOM_SUB_RTC_ASCII_WRITE = 0x12,
};

enum f3rp70_m3mcom_sub_dummy {
	F3RP70_M3MCOM_SUB_PRG_STOP = 0x01,
	F3RP70_M3MCOM_SUB_PRG_RUN = 0x03,
	F3RP70_M3MCOM_SUB_CFG_DUMMY = 0x02,
	F3RP70_M3MCOM_SUB_INIT_START = 0x01,
	F3RP70_M3MCOM_SUB_INIT_END = 0x02,
	F3RP70_M3MCOM_SUB_INIT_RESET = 0x03,
};

enum f3rp70_m3mcom_sub_io {
	F3RP70_M3MCOM_SUB_IO_READ = 0x01,
	F3RP70_M3MCOM_SUB_IO_WRITE = 0x02,
};

enum f3rp70_m3mcom_sub_dev {
	F3RP70_M3MCOM_SUB_DEV_READ = 0x01,
	F3RP70_M3MCOM_SUB_DEV_WRITE = 0x02,
	F3RP70_M3MCOM_SUB_DEV_RAND_READ = 0x03,
	F3RP70_M3MCOM_SUB_DEV_RAND_WRITE = 0x04,
	F3RP70_M3MCOM_SUB_DEV_FILL_WRITE = 0x05,
	F3RP70_M3MCOM_SUB_DEV_LARGE_READ = 0x09,
	F3RP70_M3MCOM_SUB_DEV_LARGE_WRITE = 0x0a,
};

enum f3rp70_m3mcom_sub_force {
	F3RP70_M3MCOM_SUB_FORCE_SET_ADD = 0x01,
	F3RP70_M3MCOM_SUB_FORCE_SET_DEL = 0x02,
	F3RP70_M3MCOM_SUB_FORCE_SET_CLR = 0x03,
};

/* Common header byte offsets (little-endian ARM wire layout). */
#define F3RP70_M3MCOM_OFF_RES_OPT	0U
#define F3RP70_M3MCOM_OFF_COM_ID	2U
#define F3RP70_M3MCOM_OFF_DEST_SLOT	13U
#define F3RP70_M3MCOM_OFF_SUB_CODE	14U
#define F3RP70_M3MCOM_OFF_MAIN_CODE	15U
#define F3RP70_M3MCOM_OFF_DATA_SIZE	16U
#define F3RP70_M3MCOM_OFF_ERR_CODE	18U
#define F3RP70_M3MCOM_IDOPT_INTR	0x01U

/*
 * M-command wire response error codes (u16; separated from /dev/m3mcom ioctl
 * errno F3RP70_M3MCOM_ERR_*):
 *   0x8101: MODULE_NON_ERROR      0x8102: MODULE_ACCESS_ERROR
 *   0x9001: COMD_INVALID_ERROR    0x9101: BUFSIZE_ERROR
 *   0x9102: MIN_BUFSIZE_ERROR     0xa001: PARAM_INAVALD_ERROR
 *   0xc101: DEVICE_INAVALD_ERROR  0xc103: ACCESS_TYPE_ERROR
 */
#define F3RP70_M3MCOM_MCMD_ERR_NO_MODULE	0x8101U
#define F3RP70_M3MCOM_MCMD_ERR_BUS_ACCESS	0x8102U
#define F3RP70_M3MCOM_MCMD_ERR_BAD_CMD		0x9001U
#define F3RP70_M3MCOM_MCMD_ERR_BUFSIZE_MAX	0x9101U
#define F3RP70_M3MCOM_MCMD_ERR_BUFSIZE_MIN	0x9102U
#define F3RP70_M3MCOM_MCMD_ERR_BAD_PARAM	0xa001U
#define F3RP70_M3MCOM_MCMD_ERR_BAD_DEVICE	0xc101U
#define F3RP70_M3MCOM_MCMD_ERR_BAD_ACCTYPE	0xc103U

/* Device access types and device kind codes. */
#define F3RP70_M3MCOM_ACC_BIT		0U
#define F3RP70_M3MCOM_ACC_WORD		2U
#define F3RP70_M3MCOM_ACC_LONG		4U

#define F3RP70_M3MCOM_DEV_D		0x04U
#define F3RP70_M3MCOM_DEV_E		0x05U
#define F3RP70_M3MCOM_DEV_H_RELAY	0x08U
#define F3RP70_M3MCOM_DEV_I		0x09U
#define F3RP70_M3MCOM_DEV_L		0x0cU
#define F3RP70_M3MCOM_DEV_M		0x0dU
#define F3RP70_M3MCOM_DEV_R		0x12U
#define F3RP70_M3MCOM_DEV_W		0x17U
#define F3RP70_M3MCOM_DEV_X		0x18U
#define F3RP70_M3MCOM_DEV_Y		0x19U

/* Direct I/O module register kind (05-01 / 05-02). */
#define F3RP70_M3MCOM_REG_DATA		3U

/* Fixed sizes verified by static_assert against Level 1/2 public headers. */
#define F3RP70_M3MCOM_SYS_ID_BYTES	16U
#define F3RP70_M3MCOM_SYS_REV_BYTES	8U
#define F3RP70_M3MCOM_ALM_WORDS		16U
#define F3RP70_M3MCOM_UNITS		8U
#define F3RP70_M3MCOM_SLOTS		16U
#define F3RP70_M3MCOM_CPU_SLOTS		4U

/* MOD descriptor stride: input 2 B/word (data), output 4 B/word (data+mask). */
#define F3RP70_M3MCOM_MOD_IN_B_PER_W	2U
#define F3RP70_M3MCOM_MOD_OUT_B_PER_W	4U

/* Legacy m3io negative error codes verified by static_assert in ops.c. */
#define F3RP70_M3MCOM_IO_ERR_NO_MODULE	(-257)
#define F3RP70_M3MCOM_IO_ERR_BAD_PARAM	(-260)

enum f3rp70_m3mcom_dev_space {
	F3RP70_M3MCOM_SPACE_INTERNAL,
	F3RP70_M3MCOM_SPACE_COM,
	F3RP70_M3MCOM_SPACE_LINK,
};

struct f3rp70_m3mcom_sys_info {
	u8 sys_id[F3RP70_M3MCOM_SYS_ID_BYTES];
	u8 sys_rev[F3RP70_M3MCOM_SYS_REV_BYTES];
};

struct f3rp70_m3mcom_mod_info {
	u32 name;
	u16 type;
	u16 subtype;
	u8 input_bytes;
	u8 output_bytes;
};

struct f3rp70_m3mcom_rtc_time {
	int year;	/* 0..99 (2000..2099) */
	int month;	/* 1..12 */
	int day;	/* 1..31 */
	int week;	/* 0..6 (Sun..Sat) */
	int hour;	/* 0..23 */
	int minute;	/* 0..59 */
	int second;	/* 0..59 */
};

struct f3rp70_m3mcom_poll_entry {
	u8 unit;
	u8 slot;
	bool is_cpu;
	u16 module_info;
	u16 type;
	u32 req_flag_off;
	u32 res_flag_off;
	u32 req_area_off;
	u32 res_area_off;
	u32 req_size;
	u32 res_size;
	/* Display addresses for /proc/m3mcom (4.14 compatible). */
	u32 proc_req_flag;
	u32 proc_res_flag;
	u32 proc_req_area;
	u32 proc_res_area;
};

/* Dedicated scratch buffer owned by the server instance (zero stack bloat). */
struct f3rp70_m3mcom_cmd_work {
	u8 bits[F3RP70_M3MCOM_FRAME_MAX];
	u16 words[F3RP70_M3MCOM_FRAME_MAX / 2U];
	u16 xfer[F3RP70_M3MCOM_FRAME_MAX / 2U];
};

struct f3rp70_m3mcom_ops {
	void *context;
	int (*get_system)(void *ctx, struct f3rp70_m3mcom_sys_info *out);
	int (*read_module)(void *ctx, unsigned int unit, unsigned int slot,
			   struct f3rp70_m3mcom_mod_info *out);
	int (*read_factors)(void *ctx, u16 *err, u16 *alm);
	int (*read_rtc)(void *ctx, struct f3rp70_m3mcom_rtc_time *out);
	int (*write_rtc)(void *ctx, const struct f3rp70_m3mcom_rtc_time *tm,
			 bool set_date, bool set_time);
	int (*read_io_reg)(void *ctx, unsigned int unit, unsigned int slot,
			   unsigned int width, unsigned int first,
			   unsigned int count, void *buf);
	int (*write_io_reg)(void *ctx, unsigned int unit, unsigned int slot,
			    unsigned int width, unsigned int first,
			    unsigned int count, const void *buf);
	int (*read_io_input)(void *ctx, unsigned int unit, unsigned int slot,
			     unsigned int first_word, unsigned int words,
			     u16 *out);
	int (*read_io_output)(void *ctx, unsigned int unit, unsigned int slot,
			      unsigned int first_word, unsigned int words,
			      u16 *out);
	int (*write_io_output)(void *ctx, unsigned int unit, unsigned int slot,
			       unsigned int first_word, unsigned int words,
			       const u16 *data, const u16 *mask);
	int (*read_dev_words)(void *ctx, enum f3rp70_m3mcom_dev_space space,
			      bool is_reg, s32 no, s32 num, u16 *out);
	int (*write_dev_words)(void *ctx, enum f3rp70_m3mcom_dev_space space,
			       bool is_reg, s32 no, s32 num, const u16 *in);
	int (*read_dev_bits)(void *ctx, enum f3rp70_m3mcom_dev_space space,
			     s32 no, s32 num, u8 *out);
	int (*write_dev_bits)(void *ctx, enum f3rp70_m3mcom_dev_space space,
			      s32 no, s32 num, const u8 *in);
};

/* Alignment-safe little-endian wire helpers shared across cmd/dev/server. */
static inline u16 f3rp70_m3mcom_cmd_get_u16(const u8 *p)
{
	return (u16)p[0] | ((u16)p[1] << 8);
}

static inline void f3rp70_m3mcom_cmd_put_u16(u8 *p, u16 v)
{
	p[0] = (u8)(v & 0xffU);
	p[1] = (u8)(v >> 8);
}

static inline void f3rp70_m3mcom_cmd_put_u32(u8 *p, u32 v)
{
	p[0] = (u8)(v & 0xffU);
	p[1] = (u8)((v >> 8) & 0xffU);
	p[2] = (u8)((v >> 16) & 0xffU);
	p[3] = (u8)((v >> 24) & 0xffU);
}

/*
 * Legacy 32-bit M-command fields on the 16-bit bus are stored in WORDSWAP
 * order: upper 16 bits in the first LE word, lower 16 bits in the second.
 */
static inline u32 f3rp70_m3mcom_cmd_get_u32_ws(const u8 *p)
{
	return ((u32)f3rp70_m3mcom_cmd_get_u16(p) << 16) |
	       (u32)f3rp70_m3mcom_cmd_get_u16(p + 2);
}

static inline unsigned int f3rp70_m3mcom_cmd_bits_to_words(unsigned int bits)
{
	if (!bits)
		return 0;
	return ((bits - 1U) >> 4) + 1U;
}

int f3rp70_m3mcom_cmd_build_io_entry(u8 unit, u8 slot, u16 mod_type,
				     u16 subtype, u32 mod_addr,
				     u16 req_coms, u16 res_coms,
				     unsigned int self_cpu,
				     const u16 req_cactl[F3RP70_M3MCOM_CACTL_WORDS],
				     const u16 res_cactl[F3RP70_M3MCOM_CACTL_WORDS],
				     struct f3rp70_m3mcom_poll_entry *out);

void f3rp70_m3mcom_cmd_build_error_res(const u8 req[F3RP70_M3MCOM_FRAME_MAX],
				       u8 res[F3RP70_M3MCOM_FRAME_MAX],
				       u16 err_code);

void f3rp70_m3mcom_cmd_exec(const struct f3rp70_m3mcom_ops *ops,
			    struct f3rp70_m3mcom_cmd_work *work,
			    const u8 req[F3RP70_M3MCOM_FRAME_MAX],
			    u8 res[F3RP70_M3MCOM_FRAME_MAX],
			    u32 max_res_size);

#endif
