/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_PHY_DUMP_ARGS_H
#define F3RP70_PHY_DUMP_ARGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "f3rp70_phy_dump_uapi.h"

#define F3RP70_PHY_DUMP_C22_VALUE_COUNT		7U
#define F3RP70_PHY_DUMP_MAX_IFACES		16U
#define F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT	2U

extern const char * const
f3rp70_phy_dump_args_default_ifaces[F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT];

struct f3rp70_phy_dump_c22_spec {
	uint8_t reg;
	const char *name;
};

struct f3rp70_phy_dump_mmd_spec {
	uint8_t devad;
	uint16_t reg;
};

struct f3rp70_phy_dump_args {
	bool help;
	bool list;
	size_t iface_count;
	const char *ifaces[F3RP70_PHY_DUMP_MAX_IFACES];
	uint32_t c22_mask;
	uint32_t mmd_mask;
	bool want_converter;
	bool want_link;
};

extern const struct f3rp70_phy_dump_c22_spec
f3rp70_phy_dump_args_c22_list[F3RP70_PHY_DUMP_C22_VALUE_COUNT];

extern const struct f3rp70_phy_dump_mmd_spec
f3rp70_phy_dump_args_mmd_list[F3RP70_PHY_DUMP_MMD_VALUE_COUNT];

int f3rp70_phy_dump_args_parse(int argc, char **argv,
			       struct f3rp70_phy_dump_args *args,
			       char *errbuf, size_t errbuf_size);
bool f3rp70_phy_dump_args_want_c22(const struct f3rp70_phy_dump_args *args,
				   size_t index);
bool f3rp70_phy_dump_args_want_c22_any(const struct f3rp70_phy_dump_args *args);
bool f3rp70_phy_dump_args_want_mmd(const struct f3rp70_phy_dump_args *args,
				   size_t index);
bool f3rp70_phy_dump_args_want_mmd_any(const struct f3rp70_phy_dump_args *args);
void f3rp70_phy_dump_args_print_list(FILE *out);

#endif
