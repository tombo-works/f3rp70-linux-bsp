// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "f3rp70_phy_dump_internal.h"

static int f3rp70_phy_dump_sysfs_read_line(const char *path, char *buf,
					   size_t size)
{
	FILE *fp;
	size_t len;

	fp = fopen(path, "r");
	if (!fp)
		return -errno;

	if (!fgets(buf, (int)size, fp)) {
		int err = ferror(fp) ? -errno : -ENODATA;

		fclose(fp);
		return err;
	}
	fclose(fp);

	len = strlen(buf);
	while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
		buf[--len] = '\0';

	return len > 0 ? 0 : -ENODATA;
}

static int f3rp70_phy_dump_sysfs_parse_u32(const char *text, int base,
					   uint32_t *out)
{
	char *end;
	unsigned long val;

	if (!text || !text[0] || text[0] == '-' || text[0] == '+')
		return -EINVAL;

	errno = 0;
	val = strtoul(text, &end, base);
	if (errno || *end || val > UINT32_MAX)
		return -EINVAL;

	*out = (uint32_t)val;
	return 0;
}

static bool f3rp70_phy_dump_sysfs_valid_phy_id(const char *text, uint32_t *out)
{
	size_t i;

	if (strlen(text) != 10 || text[0] != '0' ||
	    (text[1] != 'x' && text[1] != 'X'))
		return false;

	for (i = 2; i < 10; i++) {
		char c = text[i];

		if (!((c >= '0' && c <= '9') ||
		      (c >= 'a' && c <= 'f') ||
		      (c >= 'A' && c <= 'F')))
			return false;
	}

	return f3rp70_phy_dump_sysfs_parse_u32(text + 2, 16, out) == 0;
}

static int f3rp70_phy_dump_sysfs_read_netdev(const struct f3rp70_phy_dump_env *env,
					     const char *ifname,
					     struct f3rp70_phy_dump_ifinfo *info,
					     char *errbuf, size_t errbuf_size)
{
	char path[PATH_MAX + 32];
	char line[128];
	struct stat st;
	uint32_t flags = 0;

	snprintf(path, sizeof(path), "%s/class/net/%s", env->sysfs_root, ifname);
	if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s is absent from sysfs", ifname);
		return -ENODEV;
	}

	snprintf(path, sizeof(path), "%s/class/net/%s/ifindex",
		 env->sysfs_root, ifname);
	if (f3rp70_phy_dump_sysfs_read_line(path, line, sizeof(line)) ||
	    f3rp70_phy_dump_sysfs_parse_u32(line, 10, &info->ifindex) ||
	    !info->ifindex) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has invalid or unreadable ifindex",
			 ifname);
		return -EINVAL;
	}

	snprintf(path, sizeof(path), "%s/class/net/%s/address",
		 env->sysfs_root, ifname);
	if (f3rp70_phy_dump_sysfs_read_line(path, info->mac, sizeof(info->mac))) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has no readable MAC address", ifname);
		return -EINVAL;
	}

	snprintf(path, sizeof(path), "%s/class/net/%s/flags",
		 env->sysfs_root, ifname);
	if (f3rp70_phy_dump_sysfs_read_line(path, line, sizeof(line)) ||
	    strncmp(line, "0x", 2) ||
	    f3rp70_phy_dump_sysfs_parse_u32(line + 2, 16, &flags)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has invalid or unreadable flags", ifname);
		return -EINVAL;
	}
	if (!(flags & IFF_UP)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s is not administratively UP", ifname);
		return -ENETDOWN;
	}

	snprintf(path, sizeof(path), "%s/class/net/%s/operstate",
		 env->sysfs_root, ifname);
	if (f3rp70_phy_dump_sysfs_read_line(path, info->operstate,
					    sizeof(info->operstate))) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has no readable operstate", ifname);
		return -EINVAL;
	}
	return 0;
}

static int f3rp70_phy_dump_sysfs_read_phydev(const struct f3rp70_phy_dump_env *env,
					     const char *ifname,
					     struct f3rp70_phy_dump_ifinfo *info,
					     char *errbuf, size_t errbuf_size)
{
	char path[PATH_MAX + 32];
	char resolved[PATH_MAX];
	char driver_resolved[PATH_MAX];
	struct stat st;
	const char *base, *colon, *drv_base;
	size_t bus_len;

	snprintf(path, sizeof(path), "%s/class/net/%s/phydev",
		 env->sysfs_root, ifname);
	if (!realpath(path, resolved) || stat(resolved, &st) != 0 ||
	    !S_ISDIR(st.st_mode)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has no resolvable phydev sysfs link",
			 ifname);
		return -ENODEV;
	}

	base = strrchr(resolved, '/');
	base = base ? base + 1 : resolved;
	colon = strrchr(base, ':');
	if (!colon || colon == base) {
		snprintf(errbuf, errbuf_size,
			 "interface %s phydev target has no MDIO address",
			 ifname);
		return -EINVAL;
	}

	bus_len = (size_t)(colon - base);
	if (bus_len >= sizeof(info->phy_bus)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s MDIO bus ID too long", ifname);
		return -EOVERFLOW;
	}
	memcpy(info->phy_bus, base, bus_len);
	info->phy_bus[bus_len] = '\0';

	if (!strcmp(colon + 1, "03") || !strcmp(colon + 1, "3")) {
		info->phy_addr = F3RP70_PHY_DUMP_PHY_ADDR_ETH0;
	} else if (!strcmp(colon + 1, "07") || !strcmp(colon + 1, "7")) {
		info->phy_addr = F3RP70_PHY_DUMP_PHY_ADDR_ETH1;
	} else {
		snprintf(errbuf, errbuf_size,
			 "interface %s uses unsupported PHY address '%s'",
			 ifname, colon + 1);
		return -ENODEV;
	}

	snprintf(path, sizeof(path), "%s/phy_id", resolved);
	if (f3rp70_phy_dump_sysfs_read_line(path, info->phy_id_text,
					    sizeof(info->phy_id_text)) ||
	    !f3rp70_phy_dump_sysfs_valid_phy_id(info->phy_id_text,
						&info->phy_id)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s has invalid or unreadable sysfs phy_id",
			 ifname);
		return -EINVAL;
	}
	if ((info->phy_id & F3RP70_PHY_DUMP_KSZ9031_ID_MASK) !=
	    F3RP70_PHY_DUMP_KSZ9031_ID) {
		snprintf(errbuf, errbuf_size,
			 "interface %s uses unsupported PHY ID %s",
			 ifname, info->phy_id_text);
		return -ENODEV;
	}

	snprintf(path, sizeof(path), "%s/driver", resolved);
	if (!realpath(path, driver_resolved)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s PHY has no bound driver", ifname);
		return -ENODEV;
	}
	drv_base = strrchr(driver_resolved, '/');
	drv_base = drv_base ? drv_base + 1 : driver_resolved;
	if (snprintf(info->phy_driver, sizeof(info->phy_driver), "%s", drv_base) >=
	    (int)sizeof(info->phy_driver)) {
		snprintf(errbuf, errbuf_size,
			 "interface %s PHY driver name too long", ifname);
		return -EOVERFLOW;
	}

	snprintf(path, sizeof(path), "%s/phy_interface", resolved);
	if (f3rp70_phy_dump_sysfs_read_line(path, info->phy_interface,
					    sizeof(info->phy_interface))) {
		snprintf(errbuf, errbuf_size,
			 "interface %s PHY has no readable phy_interface",
			 ifname);
		return -EINVAL;
	}
	return 0;
}

int __f3rp70_phy_dump_sysfs_resolve_phy(const struct f3rp70_phy_dump_env *env,
					const char *ifname,
					struct f3rp70_phy_dump_ifinfo *info,
					char *errbuf, size_t errbuf_size)
{
	int ret;

	memset(info, 0, sizeof(*info));
	if (snprintf(info->name, sizeof(info->name), "%s", ifname) >=
	    (int)sizeof(info->name)) {
		snprintf(errbuf, errbuf_size, "interface name too long: %s",
			 ifname);
		return -ENAMETOOLONG;
	}

	ret = f3rp70_phy_dump_sysfs_read_netdev(env, ifname, info, errbuf,
						errbuf_size);
	if (ret)
		return ret;
	return f3rp70_phy_dump_sysfs_read_phydev(env, ifname, info, errbuf,
						 errbuf_size);
}

bool __f3rp70_phy_dump_sysfs_module_loaded(const struct f3rp70_phy_dump_env *env)
{
	char path[PATH_MAX];
	struct stat st;

	snprintf(path, sizeof(path), "%s/module/%s", env->sysfs_root,
		 F3RP70_PHY_DUMP_MODULE_SYSFS_NAME);
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool __f3rp70_phy_dump_sysfs_module_file_exists(const struct f3rp70_phy_dump_env *env,
						const char *kernel_release)
{
	static const char * const subdirs[] = {
		"updates",
		"kernel/drivers/f3rp70/f3rp70-phy-dump",
	};
	static const char * const suffixes[] = {
		"",
		".xz",
		".zst",
		".gz",
	};
	char path[PATH_MAX];
	struct stat st;
	size_t i, j;

	if (!env || !env->module_root || !kernel_release || !kernel_release[0])
		return false;

	for (i = 0; i < sizeof(subdirs) / sizeof(subdirs[0]); i++) {
		for (j = 0; j < sizeof(suffixes) / sizeof(suffixes[0]); j++) {
			int n = snprintf(path, sizeof(path), "%s/%s/%s/%s%s",
					 env->module_root, kernel_release,
					 subdirs[i], F3RP70_PHY_DUMP_MODULE_FILE,
					 suffixes[j]);

			if (n > 0 && (size_t)n < sizeof(path) &&
			    stat(path, &st) == 0 && S_ISREG(st.st_mode))
				return true;
		}
	}
	return false;
}
