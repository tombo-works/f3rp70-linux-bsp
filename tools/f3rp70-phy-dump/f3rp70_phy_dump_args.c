// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "f3rp70_phy_dump_args.h"

#define F3RP70_PHY_DUMP_C22_ALL_MASK \
	((1U << F3RP70_PHY_DUMP_C22_VALUE_COUNT) - 1U)
#define F3RP70_PHY_DUMP_MMD_ALL_MASK \
	((1U << F3RP70_PHY_DUMP_MMD_VALUE_COUNT) - 1U)

#define F3RP70_PHY_DUMP_PREFIX_C22	"phy.c22."
#define F3RP70_PHY_DUMP_PREFIX_MMD	"phy.mmd."
#define F3RP70_PHY_DUMP_PREFIX_IFACE	"--interface="
#define F3RP70_PHY_DUMP_PREFIX_SHOW	"--show="

const char * const
f3rp70_phy_dump_args_default_ifaces[F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT] = {
	"eth0",
	"eth1",
};

/*
 * IEEE 802.3 Clause 22 read-only allowlist (BMCR, PHYSID1/2, ADVERTISE, LPA,
 * CTRL1000, ESTATUS). Register 0x01 (BMSR) is intentionally excluded: bit 2
 * (Link Status) is Latch-Low (Clear-on-Read), so an out-of-band diagnostic
 * read could consume a transient link-down event before phylib observes it.
 */
const struct f3rp70_phy_dump_c22_spec
f3rp70_phy_dump_args_c22_list[F3RP70_PHY_DUMP_C22_VALUE_COUNT] = {
	{ 0x00, "00" },	/* MII_BMCR: Basic Mode Control */
	{ 0x02, "02" },	/* MII_PHYSID1: PHY Identifier 1 */
	{ 0x03, "03" },	/* MII_PHYSID2: PHY Identifier 2 */
	{ 0x04, "04" },	/* MII_ADVERTISE: Auto-Negotiation Advertisement */
	{ 0x05, "05" },	/* MII_LPA: Link Partner Ability */
	{ 0x09, "09" },	/* MII_CTRL1000: 1000BASE-T Control */
	{ 0x0f, "0f" },	/* MII_ESTATUS: Extended Status */
};

const struct f3rp70_phy_dump_mmd_spec
f3rp70_phy_dump_args_mmd_list[F3RP70_PHY_DUMP_MMD_VALUE_COUNT] =
	F3RP70_PHY_DUMP_MMD_ALLOWLIST_INIT;

static int f3rp70_phy_dump_args_add_iface(struct f3rp70_phy_dump_args *args,
					  const char *name, char *errbuf,
					  size_t errbuf_size)
{
	const unsigned char *p;
	size_t i;

	if (!name || !name[0] || strlen(name) >= F3RP70_PHY_DUMP_IFNAME_SIZE ||
	    !strcmp(name, ".") || !strcmp(name, "..")) {
		snprintf(errbuf, errbuf_size,
			 "--interface has invalid IFNAME '%s'",
			 name ? name : "");
		return -EINVAL;
	}

	for (p = (const unsigned char *)name; *p; p++) {
		if (isspace(*p) || *p == '/') {
			snprintf(errbuf, errbuf_size,
				 "--interface has invalid IFNAME '%s'", name);
			return -EINVAL;
		}
	}

	for (i = 0; i < args->iface_count; i++) {
		if (!strcmp(args->ifaces[i], name)) {
			snprintf(errbuf, errbuf_size,
				 "duplicate interface '%s'", name);
			return -EINVAL;
		}
	}

	if (args->iface_count >= F3RP70_PHY_DUMP_MAX_IFACES) {
		snprintf(errbuf, errbuf_size, "too many --interface options");
		return -EINVAL;
	}

	args->ifaces[args->iface_count++] = name;
	return 0;
}

static int f3rp70_phy_dump_args_add_show(struct f3rp70_phy_dump_args *args,
					 const char *item, char *errbuf,
					 size_t errbuf_size)
{
	size_t i;

	if (!item || !item[0]) {
		snprintf(errbuf, errbuf_size, "unsupported --show ITEM ''");
		return -EINVAL;
	}

	if (!strcmp(item, "phy")) {
		args->c22_mask |= F3RP70_PHY_DUMP_C22_ALL_MASK;
		args->mmd_mask |= F3RP70_PHY_DUMP_MMD_ALL_MASK;
		return 0;
	}
	if (!strcmp(item, "phy.c22")) {
		args->c22_mask |= F3RP70_PHY_DUMP_C22_ALL_MASK;
		return 0;
	}
	if (!strcmp(item, "phy.mmd")) {
		args->mmd_mask |= F3RP70_PHY_DUMP_MMD_ALL_MASK;
		return 0;
	}
	if (!strcmp(item, "converter") || !strcmp(item, "converter.10")) {
		args->want_converter = true;
		return 0;
	}
	if (!strcmp(item, "link")) {
		args->want_link = true;
		return 0;
	}

	if (!strncmp(item, F3RP70_PHY_DUMP_PREFIX_C22,
		     sizeof(F3RP70_PHY_DUMP_PREFIX_C22) - 1)) {
		const char *reg_name = item + sizeof(F3RP70_PHY_DUMP_PREFIX_C22) - 1;

		for (i = 0; i < F3RP70_PHY_DUMP_C22_VALUE_COUNT; i++) {
			if (!strcmp(reg_name, f3rp70_phy_dump_args_c22_list[i].name)) {
				args->c22_mask |= 1U << i;
				return 0;
			}
		}
	}

	if (!strncmp(item, F3RP70_PHY_DUMP_PREFIX_MMD,
		     sizeof(F3RP70_PHY_DUMP_PREFIX_MMD) - 1)) {
		const char *mmd_name = item + sizeof(F3RP70_PHY_DUMP_PREFIX_MMD) - 1;

		for (i = 0; i < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; i++) {
			char label[8];

			snprintf(label, sizeof(label), "%02x:%02x",
				 f3rp70_phy_dump_args_mmd_list[i].devad,
				 f3rp70_phy_dump_args_mmd_list[i].reg);
			if (!strcmp(mmd_name, label)) {
				args->mmd_mask |= 1U << i;
				return 0;
			}
		}
	}

	snprintf(errbuf, errbuf_size, "unsupported --show ITEM '%s'", item);
	return -EINVAL;
}

int f3rp70_phy_dump_args_parse(int argc, char **argv,
			       struct f3rp70_phy_dump_args *args,
			       char *errbuf, size_t errbuf_size)
{
	bool show_selected = false;
	int i;

	memset(args, 0, sizeof(*args));
	if (errbuf && errbuf_size)
		errbuf[0] = '\0';

	for (i = 1; i < argc; i++) {
		const char *arg = argv[i];

		if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
			args->help = true;
		} else if (!strcmp(arg, "--list")) {
			args->list = true;
		} else if (!strcmp(arg, "--interface")) {
			if (i + 1 >= argc) {
				snprintf(errbuf, errbuf_size,
					 "--interface needs IFNAME");
				return -EINVAL;
			}
			if (f3rp70_phy_dump_args_add_iface(args, argv[++i],
							   errbuf, errbuf_size))
				return -EINVAL;
		} else if (!strncmp(arg, F3RP70_PHY_DUMP_PREFIX_IFACE,
				    sizeof(F3RP70_PHY_DUMP_PREFIX_IFACE) - 1)) {
			const char *val =
				arg + sizeof(F3RP70_PHY_DUMP_PREFIX_IFACE) - 1;

			if (f3rp70_phy_dump_args_add_iface(args, val,
							   errbuf, errbuf_size))
				return -EINVAL;
		} else if (!strcmp(arg, "--show")) {
			if (i + 1 >= argc) {
				snprintf(errbuf, errbuf_size,
					 "--show needs ITEM");
				return -EINVAL;
			}
			if (f3rp70_phy_dump_args_add_show(args, argv[++i],
							  errbuf, errbuf_size))
				return -EINVAL;
			show_selected = true;
		} else if (!strncmp(arg, F3RP70_PHY_DUMP_PREFIX_SHOW,
				    sizeof(F3RP70_PHY_DUMP_PREFIX_SHOW) - 1)) {
			const char *val =
				arg + sizeof(F3RP70_PHY_DUMP_PREFIX_SHOW) - 1;

			if (f3rp70_phy_dump_args_add_show(args, val,
							  errbuf, errbuf_size))
				return -EINVAL;
			show_selected = true;
		} else {
			snprintf(errbuf, errbuf_size,
				 "unsupported or invalid argument: %s", arg);
			return -EINVAL;
		}
	}

	if (!args->iface_count) {
		size_t idx;

		for (idx = 0; idx < F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT; idx++)
			args->ifaces[idx] = f3rp70_phy_dump_args_default_ifaces[idx];
		args->iface_count = F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT;
	}

	if (!show_selected) {
		args->c22_mask = F3RP70_PHY_DUMP_C22_ALL_MASK;
		args->mmd_mask = F3RP70_PHY_DUMP_MMD_ALL_MASK;
		args->want_converter = true;
		args->want_link = true;
	}

	return 0;
}

bool f3rp70_phy_dump_args_want_c22(const struct f3rp70_phy_dump_args *args,
				   size_t index)
{
	if (index >= F3RP70_PHY_DUMP_C22_VALUE_COUNT)
		return false;
	return (args->c22_mask & (1U << index)) != 0;
}

bool f3rp70_phy_dump_args_want_c22_any(const struct f3rp70_phy_dump_args *args)
{
	return args->c22_mask != 0;
}

bool f3rp70_phy_dump_args_want_mmd(const struct f3rp70_phy_dump_args *args,
				   size_t index)
{
	if (index >= F3RP70_PHY_DUMP_MMD_VALUE_COUNT)
		return false;
	return (args->mmd_mask & (1U << index)) != 0;
}

bool f3rp70_phy_dump_args_want_mmd_any(const struct f3rp70_phy_dump_args *args)
{
	return args->mmd_mask != 0;
}

void f3rp70_phy_dump_args_print_list(FILE *out)
{
	size_t i;

	fputs("phy\nphy.c22\nphy.mmd\n", out);
	for (i = 0; i < F3RP70_PHY_DUMP_C22_VALUE_COUNT; i++)
		fprintf(out, "phy.c22.%s\n", f3rp70_phy_dump_args_c22_list[i].name);
	for (i = 0; i < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; i++)
		fprintf(out, "phy.mmd.%02x:%02x\n",
			f3rp70_phy_dump_args_mmd_list[i].devad,
			f3rp70_phy_dump_args_mmd_list[i].reg);
	fputs("converter\nconverter.10\nlink\n", out);
}
