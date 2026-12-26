/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 Tombo Works */

#ifndef F3RP70_PHY_DUMP_INTERNAL_H
#define F3RP70_PHY_DUMP_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "f3rp70_phy_dump_args.h"
#include "f3rp70_phy_dump_uapi.h"

#define F3RP70_PHY_DUMP_MODULE_NAME		"f3rp70-phy-dump"
#define F3RP70_PHY_DUMP_MODULE_SYSFS_NAME	"f3rp70_phy_dump"
#define F3RP70_PHY_DUMP_MODULE_FILE		"f3rp70-phy-dump.ko"

struct f3rp70_phy_dump_env {
	const char *sysfs_root;
	const char *dev_path;
	const char *module_root;
	const char *proc_uptime;
};

struct f3rp70_phy_dump_ifinfo {
	char name[F3RP70_PHY_DUMP_IFNAME_SIZE];
	uint32_t ifindex;
	char mac[32];
	char operstate[32];
	char phy_bus[F3RP70_PHY_DUMP_BUS_ID_SIZE];
	uint32_t phy_addr;
	char phy_driver[F3RP70_PHY_DUMP_DRIVER_SIZE];
	char phy_id_text[16];
	uint32_t phy_id;
	char phy_interface[32];
};

struct f3rp70_phy_dump_link_info {
	bool detected;
	bool speed_known;
	uint32_t speed;
	const char *duplex;
	const char *autoneg;
};

int __f3rp70_phy_dump_sysfs_resolve_phy(const struct f3rp70_phy_dump_env *env,
					const char *ifname,
					struct f3rp70_phy_dump_ifinfo *info,
					char *errbuf, size_t errbuf_size);
bool __f3rp70_phy_dump_sysfs_module_loaded(const struct f3rp70_phy_dump_env *env);
bool __f3rp70_phy_dump_sysfs_module_file_exists(const struct f3rp70_phy_dump_env *env,
						const char *kernel_release);

int __f3rp70_phy_dump_io_ensure_device(const struct f3rp70_phy_dump_env *env,
				       const char *kernel_release,
				       char *errbuf, size_t errbuf_size);
int __f3rp70_phy_dump_io_read_c22(const char *ifname, uint32_t phy_addr,
				  uint16_t reg, uint16_t *value,
				  char *errbuf, size_t errbuf_size);
int __f3rp70_phy_dump_io_read_mmd(const struct f3rp70_phy_dump_env *env,
				  const struct f3rp70_phy_dump_ifinfo *info,
				  struct f3rp70_phy_dump_mmd_read *out,
				  char *errbuf, size_t errbuf_size);
int __f3rp70_phy_dump_io_read_converter(const struct f3rp70_phy_dump_env *env,
					const struct f3rp70_phy_dump_ifinfo *info,
					struct f3rp70_phy_dump_converter_read *out,
					char *errbuf, size_t errbuf_size);
int __f3rp70_phy_dump_io_read_link(const char *ifname,
				   struct f3rp70_phy_dump_link_info *out,
				   char *errbuf, size_t errbuf_size);

#endif
