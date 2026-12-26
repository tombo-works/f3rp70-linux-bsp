/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2014-2015 Yokogawa Electric Corporation
 * Copyright (C) 2026 Tombo Works
 */

#ifndef F3RP70_BUS_REGS_H
#define F3RP70_BUS_REGS_H

#include "f3rp70_bus.h"

/*
 * F3RP70 shared bus MMIO region indices, minimum sizes, and legacy ARM32
 * register layouts. Physical base addresses are owned solely by the DT "reg"
 * / "reg-names" properties on ykgw,f3rp70-bus.
 * Corresponds to drivers/f3rp7x/ (F3IOMOD_T, F3SIP_T, F3IPB_T, BIC_T, PL ICR).
 */
enum f3rp70_bus_region {
	F3RP70_BUS_REG_BIC_LOW,		/* DT "bic-low": BIC 0x000..0x227 */
	F3RP70_BUS_REG_BIC_HIGH,	/* DT "bic-high": BIC 0x22c..0x5bf */
	F3RP70_BUS_REG_COM,		/* DT "com": 32 KiB CPU COM area */
	F3RP70_BUS_REG_SYS,		/* DT "sys": 4 KiB system info table */
	F3RP70_BUS_REG_MOD,		/* DT "mod": 8 KiB module table */
	F3RP70_BUS_REG_IRQ_TABLE,	/* DT "irq-table": F3IPB_T shared mem */
	F3RP70_BUS_REG_DMA_BUF,		/* DT "dma-buf": 4 KiB on-chip DMA buf */
	F3RP70_BUS_REG_FLC_BUF,		/* DT "flc-buf": 40,208 B FL-net DPRAM */
	F3RP70_BUS_REG_PL_ICR,		/* DT "pl-icr": PL alarm controller */
	F3RP70_BUS_REG_COUNT,
};

/*
 * BIC MMIO is split around 0x228..0x22b (4 bytes) because those status LED
 * control registers are exclusively owned by f3rp70-syshw.
 */
#define F3RP70_BUS_BIC_SIZE		0x5c0U
#define F3RP70_BUS_BIC_LOW_SIZE		0x228U
#define F3RP70_BUS_BIC_HIGH_OFFSET	0x22cU
#define F3RP70_BUS_BIC_HIGH_SIZE \
	(F3RP70_BUS_BIC_SIZE - F3RP70_BUS_BIC_HIGH_OFFSET)
#define F3RP70_BUS_SYS_SIZE		0x1000U
#define F3RP70_BUS_MOD_ENTRY_SIZE	64U
#define F3RP70_BUS_MOD_SIZE \
	(F3RP70_BUS_MOD_ENTRY_SIZE * F3RP70_BUS_MOD_COUNT)
#define F3RP70_BUS_IRQ_TABLE_SIZE	0x2000U
/*
 * BIC IODMAC ADR0 addresses internal shared RAM relative to the COM base
 * (0x40140000): DMA_BUF sits at +0xe000 (0x4014e000), FLC_BUF at +0x10000
 * (0x40150000).
 */
#define F3RP70_BUS_DMA_BUF_DMAC_OFF	0xe000U
#define F3RP70_BUS_FLC_DMAC_OFF		0x10000U

/* PL ICR alarm controller register offsets (legacy 4.14 f3rp7x_ras.h). */
#define F3RP70_BUS_PL_ICR_ALARM_CONTROL	0x010U
#define F3RP70_BUS_PL_ICR_ALARM_STATUS	0x014U
#define F3RP70_BUS_PL_ICR_MIN_SIZE	0x018U

/* BIC registers (offsets from BIC base). */
#define F3RP70_BUS_BIC_POWER_CONTROL	0x010U
#define F3RP70_BUS_BIC_POWER_STATUS	0x012U
#define F3RP70_BUS_BIC_LINE_CONTROL	0x014U
#define F3RP70_BUS_BIC_LINE_STATUS	0x016U
/*
 * BIC $201 holds the 0-based CPU slot index in upper nibble [7:4]; software
 * adds 1 to obtain 1-based slot numbers 1..4.
 */
#define F3RP70_BUS_BIC_SLOT		0x201U
#define F3RP70_BUS_BIC_SLOT_SHIFT	4U
#define F3RP70_BUS_BIC_WDT_RESET	0x214U
#define F3RP70_BUS_BIC_WDT_CONTROL	0x215U
#define F3RP70_BUS_BIC_WDT_CTL_CLR	0x00U
#define F3RP70_BUS_BIC_WDT_CTL_RUN	0x80U
#define F3RP70_BUS_BIC_WDT_CTL_RST	0x40U
#define F3RP70_BUS_BIC_CPU_IRQ_BASE	0x220U
#define F3RP70_BUS_BIC_CPU_IRQ_SET	0x221U
#define F3RP70_BUS_BIC_CPU_IRQ_VALUE	0x80U
#define F3RP70_BUS_BIC_CPU_IRQ_ACK	0x00U
#define F3RP70_BUS_BIC_CPU_IRQ_LANES	4U

/*
 * FA-M3 I/O-space logical bus addresses (NOT BIC MMIO offsets) used with
 * Bank 1 I/O-space reads/writes to target remote CPU slots 1..4:
 *   CPU IRQ assert:   0x20 + (slot - 1) * 0x80
 *   CPU fail status:  0x78 + (slot - 1) * 0x80
 */
#define F3RP70_BUS_BIC_CPU_IRQ_REM_BASE	0x20U
#define F3RP70_BUS_BIC_CPU_IRQ_REM_STEP	0x80U
#define F3RP70_BUS_BIC_CPU_FAIL_OFF	0x78U
#define F3RP70_BUS_BIC_CPU_FAIL_STEP	0x80U

/* Legacy 4.14 m3ras_check_LR reads 32-bit LR status at mod.ioad + 0x40. */
#define F3RP70_BUS_LR_STATUS_OFFSET	0x40U

/*
 * Legacy 4.14 BIC_T maps $22c (sysfctl) at little-endian byte offset 0x22d
 * because the 16-bit BIC register bus byte-swaps adjacent 8-bit registers
 * (0x22c is mdufctl; 0x228..0x22b belongs exclusively to f3rp70-syshw).
 */
#define F3RP70_BUS_BIC_SYSFCTL		0x22dU
#define F3RP70_BUS_BIC_SYSFCTL_FAIL	0x20U

#define F3RP70_BUS_BIC_BANK_STRIDE	16U
#define F3RP70_BUS_BIC_CRSTF		0x271U
#define F3RP70_BUS_BIC_CRSTF_RESET	0x10U
/*
 * Legacy 4.14 BIC Bank 1 broadcast command payloads:
 *   SuIobreset(): 0xfe7c resets all I/O modules on the FA-M3 bus.
 *   SuIocfail():  0xfd80 | (target_slot - 1) signals CPU fail to a peer slot.
 */
#define F3RP70_BUS_BIC_BROADCAST_RESET	0xfe7cU
#define F3RP70_BUS_BIC_BROADCAST_CFAIL	0xfd80U
#define F3RP70_BUS_BIC_STATUS		0x281U
#define F3RP70_BUS_BIC_COMMAND		0x282U
#define F3RP70_BUS_BIC_ADDRESS		0x284U
#define F3RP70_BUS_BIC_DATA		0x288U
/* BIC routes 8-bit bus transfers on odd byte lane 1 (legacy BIC_T b_data[1]). */
#define F3RP70_BUS_BIC_DATA_BYTE_LANE	1U
#define F3RP70_BUS_BIC_ERROR		0x28dU
#define F3RP70_BUS_BIC_ERR_SHIFT	3U
#define F3RP70_BUS_BIC_ERR_DATA_TIMEOUT	1U
#define F3RP70_BUS_BIC_ERR_MOD_FAILURE	2U
#define F3RP70_BUS_BIC_ERR_READ_PARITY	4U
#define F3RP70_BUS_BIC_ERR_BUS_RESPONSE	8U
#define F3RP70_BUS_BIC_ERR_NO_RESPONSE	16U
#define F3RP70_BUS_BIC_BUSY		0x80U
#define F3RP70_BUS_BIC_WAIT_MAX_POLLS	100000U

/*
 * BIC integrated IODMAC (5 channels: 0x520..0x5bf, 0x20 stride, within
 * F3RP70_BUS_REG_BIC_HIGH). On little-endian ARM32 (legacy #ifndef
 * NO_SWAP_FOR_BIC), adjacent 8-bit registers are byte-swapped across 16-bit
 * lanes just like BIC bank 0/1 status/command registers.
 */
#define F3RP70_BUS_BIC_DMAC_BASE	0x520U
#define F3RP70_BUS_BIC_DMAC_STRIDE	0x20U
#define F3RP70_BUS_DMAC_ADR0		0x00U
#define F3RP70_BUS_DMAC_ADR1		0x04U
#define F3RP70_BUS_DMAC_CNT		0x08U
#define F3RP70_BUS_DMAC_MOD		0x0cU	/* Logical $0d */
#define F3RP70_BUS_DMAC_CTL		0x0eU	/* Logical $0f */
#define F3RP70_BUS_DMAC_ERR		0x10U	/* Logical $11 */
#define F3RP70_BUS_DMAC_STS		0x11U	/* Logical $10 */

#define F3RP70_BUS_DMAC_CTL_RUN		0x01U
#define F3RP70_BUS_DMAC_CTL_STCL	0x80U
#define F3RP70_BUS_DMAC_STS_RUN		0x01U
#define F3RP70_BUS_DMAC_STS_END		0x04U
#define F3RP70_BUS_DMAC_STS_ERR		0x08U

#define F3RP70_BUS_DMAC_MOD_WRITE16	0x01U
#define F3RP70_BUS_DMAC_MOD_READ16	0x03U
#define F3RP70_BUS_DMAC_MOD_WRITE32	0x05U
#define F3RP70_BUS_DMAC_MOD_READ32	0x07U
#define F3RP70_BUS_DMAC_MOD_BURST_BIT	0x20U

/* Logical bus address bit shifts: unit [24:22], slot-1 [21:18], offset [17:0]. */
#define F3RP70_BUS_ADDR_UNIT_SHIFT	22U
#define F3RP70_BUS_ADDR_SLOT_SHIFT	18U

/* BIC command codes. */
enum f3rp70_bus_bic_command {
	F3RP70_BUS_CMD_MEM_WRITE16 = 0x00,
	F3RP70_BUS_CMD_MEM_WRITE32 = 0x01,
	F3RP70_BUS_CMD_IO_WRITE16 = 0x04,
	F3RP70_BUS_CMD_BROADCAST_WRITE = 0x05,
	F3RP70_BUS_CMD_MEM_READ16 = 0x08,
	F3RP70_BUS_CMD_MEM_READ32 = 0x09,
	F3RP70_BUS_CMD_IO_READ16 = 0x0c,
	F3RP70_BUS_CMD_MEM_WRITE8 = 0x10,
	F3RP70_BUS_CMD_IO_WRITE8 = 0x14,
	F3RP70_BUS_CMD_MEM_READ8 = 0x18,
	F3RP70_BUS_CMD_IO_READ8 = 0x1c,
};

/* SYS region offsets. */
#define F3RP70_BUS_SYS_ID		0U
#define F3RP70_BUS_SYS_REV		16U
#define F3RP70_BUS_SYS_CPUNO		32U
#define F3RP70_BUS_SYS_CPUMLT		36U
#define F3RP70_BUS_SYS_CPUAD		40U
#define F3RP70_BUS_SYS_IOADPT		56U
#define F3RP70_BUS_SYS_IOALMT		60U
#define F3RP70_BUS_SYS_INIERR		72U

/* MOD table entry offsets (64 bytes per slot, legacy F3IOMOD_T). */
enum f3rp70_bus_mod_offset {
	F3RP70_BUS_MOD_UNIT = 0,
	F3RP70_BUS_MOD_SLOT = 1,
	F3RP70_BUS_MOD_CARDID = 2,
	F3RP70_BUS_MOD_TYPE = 4,
	F3RP70_BUS_MOD_SUBTYPE = 6,
	F3RP70_BUS_MOD_NAME = 8,
	F3RP70_BUS_MOD_PREPARED = 12,
	F3RP70_BUS_MOD_INPUT_BYTES = 14,
	F3RP70_BUS_MOD_OUTPUT_BYTES = 15,
	F3RP70_BUS_MOD_INPUT_OFFSET = 16,
	F3RP70_BUS_MOD_OUTPUT_OFFSET = 18,
	F3RP70_BUS_MOD_REGISTER_BYTES = 20,
	F3RP70_BUS_MOD_REGISTER_OFFSET = 22,
	F3RP70_BUS_MOD_MODE_BYTES = 24,
	F3RP70_BUS_MOD_MODE_OFFSET = 26,
	F3RP70_BUS_MOD_STATUS_BYTES = 28,
	F3RP70_BUS_MOD_MASK_BYTES = 29,
	F3RP70_BUS_MOD_STATUS_OFFSET = 30,
	F3RP70_BUS_MOD_MASK_OFFSET = 32,
	F3RP70_BUS_MOD_ADDRESS = 36,
	F3RP70_BUS_MOD_END = 40,
	F3RP70_BUS_MOD_MDIF0 = 44,
	F3RP70_BUS_MOD_MDIF1 = 46,
	F3RP70_BUS_MOD_REF_BFS = 48,
	F3RP70_BUS_MOD_REF_BFE = 50,
	F3RP70_BUS_MOD_REQ_COMS = 52,
	F3RP70_BUS_MOD_REQ_COME = 54,
	F3RP70_BUS_MOD_RES_COMS = 56,
	F3RP70_BUS_MOD_RES_COME = 58,
	F3RP70_BUS_MOD_CSA_ST = 60,
	F3RP70_BUS_MOD_DMAFLG = 62,
};

/* COM region IOT table layout (128 x 20-byte legacy F3IOTTBL entries). */
#define F3RP70_BUS_COM_IOT_BASE		0x6d00U
#define F3RP70_BUS_IOT_ENTRY_SIZE	20U
#define F3RP70_BUS_IOT_UNIT_BYTES \
	(F3RP70_BUS_SLOTS * F3RP70_BUS_IOT_ENTRY_SIZE)
#define F3RP70_BUS_IOT_SLOT		0U
#define F3RP70_BUS_IOT_BSNO		1U
#define F3RP70_BUS_IOT_MDNM		2U
#define F3RP70_BUS_IOT_IOAD		6U
#define F3RP70_BUS_IOT_IOED		10U
#define F3RP70_BUS_IOT_RSV		14U
#define F3RP70_BUS_IOT_MDID		15U
#define F3RP70_BUS_IOT_MDIF		16U
#define F3RP70_BUS_IOT_FLAG		18U

/* Legacy FA-M3 fixed I/O bus window and IOGA register offsets. */
#define F3RP70_BUS_IOBUS_TOP		0x00700000U
#define F3RP70_BUS_MAIN_CPU_OFF		0x38000U
#define F3RP70_BUS_SLOT_WINDOW		0x80U
#define F3RP70_BUS_LR_CARD_ID		0x02U
#define F3RP70_BUS_IOGA_CADSAD		0x00U
#define F3RP70_BUS_IOGA_SLIRQC		0x08U
#define F3RP70_BUS_IOGA_SLIRQF		0x09U
#define F3RP70_BUS_IOGA_MODFC1		0x0eU
#define F3RP70_BUS_IOGA_LWADR		0x12U
#define F3RP70_BUS_IOGA_IOBFEN		0x25U
#define F3RP70_BUS_IOGA_ASICTYP		0x2fU
#define F3RP70_BUS_IOGA_SCADST		0x78U

/* Legacy F3IPB_T shared IRQ table: 128 x 32-byte entries + 28-byte header. */
#define F3RP70_BUS_IRQ_ENTRY_SIZE	32U
#define F3RP70_BUS_IRQ_QID_UNSET	((u32)-1)
#define F3RP70_BUS_IRQ_HEADER_OFFSET	4096U
#define F3RP70_BUS_IRQ_HEADER_BYTES	28U
#define F3RP70_BUS_IRQ_TABLE_USED_BYTES \
	(F3RP70_BUS_IRQ_HEADER_OFFSET + F3RP70_BUS_IRQ_HEADER_BYTES)

enum f3rp70_bus_irq_entry_offset {
	F3RP70_BUS_IRQ_ENTRY_UNIT = 0,
	F3RP70_BUS_IRQ_ENTRY_SLOT = 1,
	F3RP70_BUS_IRQ_ENTRY_MASK = 8,
	F3RP70_BUS_IRQ_ENTRY_SNDCNT = 16,
	F3RP70_BUS_IRQ_ENTRY_MODULE = 20,
	F3RP70_BUS_IRQ_ENTRY_QID = 24,
	F3RP70_BUS_IRQ_ENTRY_NEXT = 28,
};

enum f3rp70_bus_irq_header_offset {
	F3RP70_BUS_IRQ_HDR_FIRST = 0,
	F3RP70_BUS_IRQ_HDR_SELF_SLOT = 5,
	F3RP70_BUS_IRQ_HDR_SOURCE_MASK = 6,
	F3RP70_BUS_IRQ_HDR_ERRCNT_IO = 8,
	F3RP70_BUS_IRQ_HDR_ERRCNT_PASS = 12,
	F3RP70_BUS_IRQ_HDR_ERRCNT_BUS = 14,
	F3RP70_BUS_IRQ_HDR_ERRCODE_IO = 16,
	F3RP70_BUS_IRQ_HDR_ERRCODE_BUS = 24,
};

/*
 * COM region internal CPU CRA/CCA/DCA/CMI offsets.
 * Each 16-bit CCA flag slot stores the low byte (END=0x01 at +0) and the high
 * byte (REQ/RES=0x01 at +F3RP70_BUS_CPU_CCA_FLAG_HI_OFF) in little-endian RAM.
 */
#define F3RP70_BUS_CPU_CRA_BASE		0x2a00U
#define F3RP70_BUS_CPU_CCA_FLAG_HI_OFF	1U
#define F3RP70_BUS_CPU_CCA_RES_SIZE_OFF	0x10U
#define F3RP70_BUS_CPU_RINGS		(F3RP70_BUS_CPU_SLOTS * 2U)
#define F3RP70_BUS_CPU_DCA_PAYLOAD	0x10U
#define F3RP70_BUS_CPU_CMI_ERRLDFCT	0x18U	/* CMI +24: error factor */
#define F3RP70_BUS_CPU_CMI_ALMLDFCT	0x1aU	/* CMI +26: 16 alarm factors */
#define F3RP70_BUS_CPU_CMI_STARTUP	0x3eU	/* CMI +62: startup flag */
#define F3RP70_BUS_CPU_CMI_PROGRUN	0x54U	/* CMI +84: program run state */
#define F3RP70_BUS_CPU_CMI_CRAPTR	0xeeU	/* CMI +238: dynamic CRA base */

/*
 * BIC CPU IRQ status/ack lanes sit on a 16-bit byte-swapped bus starting at
 * 0x220: logical lanes 0..3 map to 0x221, 0x220, 0x223, 0x222.
 */
static inline unsigned int f3rp70_bus_cpu_irq_lane(unsigned int index)
{
	return F3RP70_BUS_BIC_CPU_IRQ_BASE + (index ^ 1U);
}

#endif
