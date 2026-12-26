// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/ethtool.h>
#include <linux/mii.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "f3rp70_phy_dump_internal.h"

#define F3RP70_PHY_DUMP_BUS_ID_CHARS \
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.:-"
/* ETHTOOL_GLINKSETTINGS carries 3 bitmaps (supported, advertising, lp_advertising). */
#define F3RP70_PHY_DUMP_ETHTOOL_MASK_SETS	3U
#define F3RP70_PHY_DUMP_ETHTOOL_MAX_WORDS	((size_t)INT8_MAX)

static bool f3rp70_phy_dump_io_valid_bus_id(const char *bus_id, size_t max_len)
{
	size_t len = strnlen(bus_id, max_len);

	if (!len || len == max_len)
		return false;
	return strspn(bus_id, F3RP70_PHY_DUMP_BUS_ID_CHARS) == len;
}

static int f3rp70_phy_dump_io_run_modprobe(char *errbuf, size_t errbuf_size)
{
	pid_t pid;
	int status;

	pid = fork();
	if (pid < 0) {
		snprintf(errbuf, errbuf_size, "fork for modprobe failed: %s",
			 strerror(errno));
		return -errno;
	}
	if (pid == 0) {
		char *argv[3];

		argv[0] = "modprobe";
		argv[1] = F3RP70_PHY_DUMP_MODULE_NAME;
		argv[2] = NULL;
		execvp("modprobe", argv);
		_exit(errno == ENOENT ? 127 : 126);
	}

	while (waitpid(pid, &status, 0) < 0) {
		if (errno == EINTR)
			continue;
		snprintf(errbuf, errbuf_size, "waitpid for modprobe failed: %s",
			 strerror(errno));
		return -errno;
	}

	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		snprintf(errbuf, errbuf_size,
			 "modprobe %s failed (exit=%d)",
			 F3RP70_PHY_DUMP_MODULE_NAME,
			 WIFEXITED(status) ? WEXITSTATUS(status) : -1);
		return -ENOENT;
	}

	return 0;
}

int __f3rp70_phy_dump_io_ensure_device(const struct f3rp70_phy_dump_env *env,
				       const char *kernel_release,
				       char *errbuf, size_t errbuf_size)
{
	struct stat st;

	/* If device node is already present (e.g. boot-loaded in Nerves), use it directly. */
	if (stat(env->dev_path, &st) == 0 && S_ISCHR(st.st_mode)) {
		if (faccessat(AT_FDCWD, env->dev_path, R_OK, AT_EACCESS) != 0) {
			snprintf(errbuf, errbuf_size,
				 "device %s is not readable: %s",
				 env->dev_path, strerror(errno));
			return -EACCES;
		}
		return 0;
	}

	if (!__f3rp70_phy_dump_sysfs_module_loaded(env)) {
		if (f3rp70_phy_dump_io_run_modprobe(errbuf, errbuf_size)) {
			if (!__f3rp70_phy_dump_sysfs_module_file_exists(env, kernel_release)) {
				char mod_err[256];

				snprintf(mod_err, sizeof(mod_err), "%s", errbuf);
				snprintf(errbuf, errbuf_size,
					 "device %s absent and %s (module file missing under %s/%s)",
					 env->dev_path, mod_err,
					 env->module_root ? env->module_root : "",
					 kernel_release ? kernel_release : "");
			}
			return -ENOENT;
		}
	}

	if (stat(env->dev_path, &st) != 0 || !S_ISCHR(st.st_mode)) {
		snprintf(errbuf, errbuf_size,
			 "device node missing after load: %s", env->dev_path);
		return -ENOENT;
	}
	if (faccessat(AT_FDCWD, env->dev_path, R_OK, AT_EACCESS) != 0) {
		snprintf(errbuf, errbuf_size, "device %s is not readable: %s",
			 env->dev_path, strerror(errno));
		return -EACCES;
	}

	return 0;
}

int __f3rp70_phy_dump_io_read_c22(const char *ifname, uint32_t phy_addr,
				  uint16_t reg, uint16_t *value,
				  char *errbuf, size_t errbuf_size)
{
	struct ifreq ifr;
	struct mii_ioctl_data *mii;
	int fd;

	fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0) {
		snprintf(errbuf, errbuf_size, "socket(AF_INET) failed: %s",
			 strerror(errno));
		return -errno;
	}

	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
	mii = (struct mii_ioctl_data *)&ifr.ifr_data;
	mii->phy_id = (uint16_t)phy_addr;
	mii->reg_num = reg;

	if (ioctl(fd, SIOCGMIIREG, &ifr) < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size,
			 "SIOCGMIIREG %s phy=%u reg=0x%02x failed: %s",
			 ifname, phy_addr, reg, strerror(-err));
		close(fd);
		return err;
	}

	close(fd);
	*value = mii->val_out;
	return 0;
}

int __f3rp70_phy_dump_io_read_mmd(const struct f3rp70_phy_dump_env *env,
				  const struct f3rp70_phy_dump_ifinfo *info,
				  struct f3rp70_phy_dump_mmd_read *out,
				  char *errbuf, size_t errbuf_size)
{
	int fd;
	size_t i;

	memset(out, 0, sizeof(*out));
	out->ifindex = info->ifindex;
	out->phy_addr = info->phy_addr;
	out->phy_id = info->phy_id;

	fd = open(env->dev_path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size, "open %s failed: %s",
			 env->dev_path, strerror(-err));
		return err;
	}

	if (ioctl(fd, F3RP70_PHY_DUMP_IOC_MMD_READ, out) < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size,
			 "MMD ioctl failed for %s (ifindex %u): %s",
			 info->name, info->ifindex, strerror(-err));
		close(fd);
		return err;
	}

	if (close(fd) != 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size, "close %s failed: %s",
			 env->dev_path, strerror(-err));
		return err;
	}

	if (out->ifindex != info->ifindex ||
	    out->phy_addr != info->phy_addr ||
	    out->phy_id != info->phy_id ||
	    out->reserved != 0 ||
	    out->end_boottime_ns < out->start_boottime_ns ||
	    strcmp(out->ifname, info->name) != 0 ||
	    strcmp(out->bus_id, info->phy_bus) != 0 ||
	    !out->driver[0]) {
		snprintf(errbuf, errbuf_size,
			 "kernel returned mismatched MMD identity for %s",
			 info->name);
		return -ENODEV;
	}

	for (i = 0; i < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; i++) {
		if (out->values[i].devad != f3rp70_phy_dump_args_mmd_list[i].devad ||
		    out->values[i].reg != f3rp70_phy_dump_args_mmd_list[i].reg ||
		    out->values[i].reserved != 0 ||
		    out->values[i].reserved2 != 0) {
			snprintf(errbuf, errbuf_size,
				 "kernel returned unexpected MMD register layout for %s",
				 info->name);
			return -EINVAL;
		}
	}

	return 0;
}

int __f3rp70_phy_dump_io_read_converter(const struct f3rp70_phy_dump_env *env,
					const struct f3rp70_phy_dump_ifinfo *info,
					struct f3rp70_phy_dump_converter_read *out,
					char *errbuf, size_t errbuf_size)
{
	uint32_t expected_addr;
	int fd;

	expected_addr = info->phy_addr == F3RP70_PHY_DUMP_PHY_ADDR_ETH0 ?
			F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH0 :
			F3RP70_PHY_DUMP_CONVERTER_ADDR_ETH1;

	memset(out, 0, sizeof(*out));
	out->ifindex = info->ifindex;
	out->phy_addr = info->phy_addr;

	fd = open(env->dev_path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size, "open %s failed: %s",
			 env->dev_path, strerror(-err));
		return err;
	}

	if (ioctl(fd, F3RP70_PHY_DUMP_IOC_CONVERTER_READ, out) < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size,
			 "converter ioctl failed for %s (ifindex %u): %s",
			 info->name, info->ifindex, strerror(-err));
		close(fd);
		return err;
	}

	if (close(fd) != 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size, "close %s failed: %s",
			 env->dev_path, strerror(-err));
		return err;
	}

	if (out->converter_addr != expected_addr || out->reserved != 0 ||
	    !f3rp70_phy_dump_io_valid_bus_id(out->bus_id, sizeof(out->bus_id))) {
		snprintf(errbuf, errbuf_size,
			 "kernel returned invalid converter identity for %s",
			 info->name);
		return -EINVAL;
	}

	return 0;
}

static const char *f3rp70_phy_dump_io_duplex_name(uint8_t duplex)
{
	if (duplex == DUPLEX_FULL)
		return "full";
	if (duplex == DUPLEX_HALF)
		return "half";
	return "unknown";
}

static const char *f3rp70_phy_dump_io_autoneg_name(uint8_t autoneg)
{
	if (autoneg == AUTONEG_ENABLE)
		return "on";
	if (autoneg == AUTONEG_DISABLE)
		return "off";
	return "unknown";
}

int __f3rp70_phy_dump_io_read_link(const char *ifname,
				   struct f3rp70_phy_dump_link_info *out,
				   char *errbuf, size_t errbuf_size)
{
	struct ifreq ifr;
	struct ethtool_value eval;
	struct {
		struct ethtool_link_settings req;
		uint32_t link_mode_data[F3RP70_PHY_DUMP_ETHTOOL_MASK_SETS *
					F3RP70_PHY_DUMP_ETHTOOL_MAX_WORDS];
	} ecmd;
	int fd;

	memset(out, 0, sizeof(*out));
	out->duplex = "unknown";
	out->autoneg = "unknown";

	fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0) {
		snprintf(errbuf, errbuf_size, "socket(AF_INET) failed: %s",
			 strerror(errno));
		return -errno;
	}

	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
	memset(&eval, 0, sizeof(eval));
	eval.cmd = ETHTOOL_GLINK;
	ifr.ifr_data = (char *)&eval;
	if (ioctl(fd, SIOCETHTOOL, &ifr) < 0) {
		int err = -errno;

		snprintf(errbuf, errbuf_size,
			 "SIOCETHTOOL(ETHTOOL_GLINK) failed for %s: %s",
			 ifname, strerror(-err));
		close(fd);
		return err;
	}
	out->detected = eval.data != 0;

	memset(&ecmd, 0, sizeof(ecmd));
	ecmd.req.cmd = ETHTOOL_GLINKSETTINGS;
	ifr.ifr_data = (char *)&ecmd.req;
	if (ioctl(fd, SIOCETHTOOL, &ifr) == 0 &&
	    ecmd.req.link_mode_masks_nwords < 0) {
		/* Widen to int before negating so INT8_MIN (-128) cannot overflow. */
		int nwords = -(int)ecmd.req.link_mode_masks_nwords;

		if (nwords >= 1 && nwords <= INT8_MAX) {
			ecmd.req.link_mode_masks_nwords = (int8_t)nwords;
			if (ioctl(fd, SIOCETHTOOL, &ifr) == 0) {
				if (ecmd.req.speed != (uint32_t)SPEED_UNKNOWN) {
					out->speed_known = true;
					out->speed = ecmd.req.speed;
				}
				out->duplex = f3rp70_phy_dump_io_duplex_name(ecmd.req.duplex);
				out->autoneg = f3rp70_phy_dump_io_autoneg_name(ecmd.req.autoneg);
			}
		}
	}

	close(fd);
	return 0;
}
