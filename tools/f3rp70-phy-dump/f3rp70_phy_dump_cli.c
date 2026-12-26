// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <linux/mii.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "f3rp70_phy_dump_internal.h"

#define F3RP70_PHY_DUMP_REPORT_INIT_CAP	4096U

struct f3rp70_phy_dump_buf {
	char *data;
	size_t len;
	size_t cap;
};

static int __attribute__((format(printf, 2, 3)))
f3rp70_phy_dump_cli_append(struct f3rp70_phy_dump_buf *buf,
			   const char *fmt, ...)
{
	va_list args, copy;
	int needed;

	va_start(args, fmt);
	va_copy(copy, args);
	needed = vsnprintf(buf->data ? buf->data + buf->len : NULL,
			   buf->cap > buf->len ? buf->cap - buf->len : 0,
			   fmt, args);
	va_end(args);
	if (needed < 0) {
		va_end(copy);
		return -EINVAL;
	}

	if (buf->len + (size_t)needed + 1 > buf->cap) {
		size_t next_cap = buf->cap ? buf->cap * 2 : F3RP70_PHY_DUMP_REPORT_INIT_CAP;
		char *grown;

		while (next_cap < buf->len + (size_t)needed + 1)
			next_cap *= 2;
		grown = realloc(buf->data, next_cap);
		if (!grown) {
			va_end(copy);
			return -ENOMEM;
		}
		buf->data = grown;
		buf->cap = next_cap;
		vsnprintf(buf->data + buf->len, buf->cap - buf->len, fmt, copy);
	}
	va_end(copy);

	buf->len += (size_t)needed;
	return 0;
}

static void f3rp70_phy_dump_cli_show_help(const struct f3rp70_phy_dump_env *env,
					  FILE *out)
{
	struct f3rp70_phy_dump_ifinfo info;
	struct utsname uts;
	struct stat st;
	char errbuf[256];
	char path[PATH_MAX];
	bool has_issues = false;
	size_t i;

	snprintf(path, sizeof(path), "%s/class/net", env->sysfs_root);
	if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
		fprintf(out, "Dependency status (missing/mismatched):\n");
		fprintf(out, "netdev sysfs tree is unavailable under %s\n",
			env->sysfs_root);
		has_issues = true;
	} else {
		for (i = 0; i < F3RP70_PHY_DUMP_DEFAULT_IFACE_COUNT; i++) {
			const char *iface = f3rp70_phy_dump_args_default_ifaces[i];

			if (__f3rp70_phy_dump_sysfs_resolve_phy(env, iface,
								&info, errbuf,
								sizeof(errbuf))) {
				if (!has_issues)
					fprintf(out, "Dependency status (missing/mismatched):\n");
				fprintf(out, "sysfs %s: %s\n", iface, errbuf);
				has_issues = true;
			}
		}
	}

	if (__f3rp70_phy_dump_sysfs_module_loaded(env)) {
		if (stat(env->dev_path, &st) != 0 || !S_ISCHR(st.st_mode)) {
			if (!has_issues)
				fprintf(out, "Dependency status (missing/mismatched):\n");
			fprintf(out, "module is loaded but device node is missing: %s\n",
				env->dev_path);
			has_issues = true;
		}
	} else if (stat(env->dev_path, &st) != 0 || !S_ISCHR(st.st_mode)) {
		if (uname(&uts) == 0 &&
		    !__f3rp70_phy_dump_sysfs_module_file_exists(env, uts.release)) {
			if (!has_issues)
				fprintf(out, "Dependency status (missing/mismatched):\n");
			fprintf(out,
				"MMD module file is missing under %s/%s (updates/ or kernel/drivers/f3rp70/f3rp70-phy-dump/)\n",
				env->module_root, uts.release);
			has_issues = true;
		}
	}

	if (has_issues)
		fputc('\n', out);

	fputs("f3rp70-phy-dump - F3RP70 PHY / converter limited report\n"
	      "\n"
	      "Usage: f3rp70-phy-dump [--interface IFNAME]... [--show ITEM]... [--list] [-h|--help]\n"
	      "\n"
	      "  --interface IFNAME  Target interface (--interface=IFNAME also accepted). Repeatable. Defaults to eth0 and eth1.\n"
	      "  --show ITEM         Items to collect (--show=ITEM also accepted). Repeatable (union). Defaults to all items.\n"
	      "  --list              List selectable --show items (passive).\n"
	      "  -h, --help          Show this help and passive dependency status.\n"
	      "\n"
	      "ITEM:\n"
	      "  phy                       All allowlisted PHY registers\n"
	      "  phy.c22 / phy.mmd         Allowlisted C22 / MMD registers\n"
	      "  phy.c22.REG               Single allowlisted C22 register (e.g. phy.c22.00)\n"
	      "  phy.mmd.DEVAD:REG         Single allowlisted MMD register (e.g. phy.mmd.02:04)\n"
	      "  converter / converter.10  Associated converter C22 register 0x10\n"
	      "  link                      Driver-reported link status via SIOCETHTOOL\n"
	      "\n"
	      "Output is written to stdout as line-oriented key=value pairs.\n"
	      "Requires root privileges and target interfaces to be administratively UP (link up is not required).\n"
	      "Collected values are not an atomic snapshot taken at a single instant. MMD reads issue\n"
	      "address-selection writes to C22 0x0d/0x0e; no PHY config write, reset, AN restart, or down/up is performed.\n"
	      "\n"
	      "Dependency checks are passive: --help never loads modules, reads PHY registers, or checks root privileges.\n",
	      out);
}

static int f3rp70_phy_dump_cli_read_uptime(const char *path, char *buf,
					   size_t size)
{
	FILE *fp;
	char line[128];
	size_t tok_len;

	fp = fopen(path, "r");
	if (!fp)
		return -errno;
	if (!fgets(line, sizeof(line), fp)) {
		fclose(fp);
		return -ENODATA;
	}
	fclose(fp);

	tok_len = strcspn(line, " \t\r\n");
	line[tok_len] = '\0';
	if (!line[0] || snprintf(buf, size, "%s", line) >= (int)size)
		return -EINVAL;
	return 0;
}

static int f3rp70_phy_dump_cli_set_oom(char *errbuf, size_t errbuf_size)
{
	snprintf(errbuf, errbuf_size, "out of memory");
	return -ENOMEM;
}

static int f3rp70_phy_dump_cli_collect_c22(const struct f3rp70_phy_dump_args *args,
					   const struct f3rp70_phy_dump_ifinfo *info,
					   struct f3rp70_phy_dump_buf *report,
					   unsigned int *value_count,
					   char *errbuf, size_t errbuf_size)
{
	size_t i;

	for (i = 0; i < F3RP70_PHY_DUMP_C22_VALUE_COUNT; i++) {
		uint16_t raw = 0;
		uint8_t reg = f3rp70_phy_dump_args_c22_list[i].reg;

		if (!f3rp70_phy_dump_args_want_c22(args, i))
			continue;
		if (__f3rp70_phy_dump_io_read_c22(info->name, info->phy_addr,
						  reg, &raw, errbuf,
						  errbuf_size))
			return -EIO;
		if (reg == MII_PHYSID1 &&
		    raw != (uint16_t)(info->phy_id >> 16)) {
			snprintf(errbuf, errbuf_size,
				 "%.15s C22 PHY ID register 0x02 disagrees with sysfs phy_id",
				 info->name);
			return -EIO;
		}
		if (reg == MII_PHYSID2 &&
		    raw != (uint16_t)(info->phy_id & 0xffffU)) {
			snprintf(errbuf, errbuf_size,
				 "%.15s C22 PHY ID register 0x03 disagrees with sysfs phy_id",
				 info->name);
			return -EIO;
		}
		if (f3rp70_phy_dump_cli_append(report,
					       "interface.%s.phy.c22.%s=0x%04x\n",
					       info->name,
					       f3rp70_phy_dump_args_c22_list[i].name,
					       raw))
			return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);
		(*value_count)++;
	}
	return 0;
}

static int f3rp70_phy_dump_cli_collect_mmd(const struct f3rp70_phy_dump_env *env,
					   const struct f3rp70_phy_dump_args *args,
					   const struct f3rp70_phy_dump_ifinfo *info,
					   struct f3rp70_phy_dump_buf *report,
					   unsigned int *value_count,
					   char *errbuf, size_t errbuf_size)
{
	struct f3rp70_phy_dump_mmd_read mmd;
	size_t i;

	if (__f3rp70_phy_dump_io_read_mmd(env, info, &mmd, errbuf, errbuf_size))
		return -EIO;
	if (f3rp70_phy_dump_cli_append(report,
				       "interface.%s.phy.mmd.snapshot_start_boottime_ns=%llu\n"
				       "interface.%s.phy.mmd.snapshot_end_boottime_ns=%llu\n",
				       info->name,
				       (unsigned long long)mmd.start_boottime_ns,
				       info->name,
				       (unsigned long long)mmd.end_boottime_ns))
		return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);
	for (i = 0; i < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; i++) {
		if (!f3rp70_phy_dump_args_want_mmd(args, i))
			continue;
		if (f3rp70_phy_dump_cli_append(report,
					       "interface.%s.phy.mmd.%02x:%02x=0x%04x\n",
					       info->name,
					       f3rp70_phy_dump_args_mmd_list[i].devad,
					       f3rp70_phy_dump_args_mmd_list[i].reg,
					       mmd.values[i].value))
			return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);
		(*value_count)++;
	}
	return 0;
}

static int f3rp70_phy_dump_cli_collect_link(const struct f3rp70_phy_dump_ifinfo *info,
					    struct f3rp70_phy_dump_buf *report,
					    char *errbuf, size_t errbuf_size)
{
	struct f3rp70_phy_dump_link_info link;
	char speed_text[32];

	if (__f3rp70_phy_dump_io_read_link(info->name, &link, errbuf,
					   errbuf_size))
		return -EIO;
	if (link.speed_known)
		snprintf(speed_text, sizeof(speed_text), "%u",
			 (unsigned int)link.speed);
	else
		snprintf(speed_text, sizeof(speed_text), "unknown");
	if (f3rp70_phy_dump_cli_append(report,
				       "interface.%s.link.detected=%s\n"
				       "interface.%s.link.speed=%s\n"
				       "interface.%s.link.duplex=%s\n"
				       "interface.%s.link.autoneg=%s\n",
				       info->name, link.detected ? "yes" : "no",
				       info->name, speed_text,
				       info->name, link.duplex,
				       info->name, link.autoneg))
		return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);
	return 0;
}

static int f3rp70_phy_dump_cli_collect_iface(const struct f3rp70_phy_dump_env *env,
					     const struct f3rp70_phy_dump_args *args,
					     const struct f3rp70_phy_dump_ifinfo *info,
					     struct f3rp70_phy_dump_buf *report,
					     unsigned int *value_count,
					     char *errbuf, size_t errbuf_size)
{
	int ret;

	if (f3rp70_phy_dump_cli_append(report,
				       "interface.%s.name=%s\n"
				       "interface.%s.ifindex=%u\n"
				       "interface.%s.mac=%s\n"
				       "interface.%s.operstate=%s\n"
				       "interface.%s.phy.bus=%s\n"
				       "interface.%s.phy.address=%u\n"
				       "interface.%s.phy.driver=%s\n"
				       "interface.%s.phy.id=%s\n"
				       "interface.%s.phy.revision=%u\n"
				       "interface.%s.phy.interface=%s\n",
				       info->name, info->name,
				       info->name, (unsigned int)info->ifindex,
				       info->name, info->mac,
				       info->name, info->operstate,
				       info->name, info->phy_bus,
				       info->name, (unsigned int)info->phy_addr,
				       info->name, info->phy_driver,
				       info->name, info->phy_id_text,
				       info->name, (unsigned int)(info->phy_id & 0xfU),
				       info->name, info->phy_interface))
		return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);

	ret = f3rp70_phy_dump_cli_collect_c22(args, info, report, value_count,
					      errbuf, errbuf_size);
	if (ret)
		return ret;

	if (args->want_converter) {
		struct f3rp70_phy_dump_converter_read conv;

		if (__f3rp70_phy_dump_io_read_converter(env, info, &conv,
							errbuf, errbuf_size))
			return -EIO;
		if (f3rp70_phy_dump_cli_append(report,
					       "interface.%s.converter.bus=%s\n"
					       "interface.%s.converter.%u.10=0x%04x\n",
					       info->name, conv.bus_id,
					       info->name,
					       (unsigned int)conv.converter_addr,
					       conv.value))
			return f3rp70_phy_dump_cli_set_oom(errbuf, errbuf_size);
		(*value_count)++;
	}

	if (f3rp70_phy_dump_args_want_mmd_any(args)) {
		ret = f3rp70_phy_dump_cli_collect_mmd(env, args, info, report,
						      value_count, errbuf,
						      errbuf_size);
		if (ret)
			return ret;
	}

	if (args->want_link)
		return f3rp70_phy_dump_cli_collect_link(info, report, errbuf,
							errbuf_size);
	return 0;
}

static int f3rp70_phy_dump_cli_run(const struct f3rp70_phy_dump_env *env,
				   int argc, char **argv, FILE *out, FILE *err)
{
	struct f3rp70_phy_dump_args args;
	struct f3rp70_phy_dump_ifinfo infos[F3RP70_PHY_DUMP_MAX_IFACES];
	struct f3rp70_phy_dump_buf report = { 0 };
	struct utsname uts;
	struct timespec now;
	struct tm tm_utc;
	char timestamp[32];
	char uptime[64];
	char errbuf[256] = "";
	unsigned int value_count = 0;
	size_t i;
	int rc = 1;

	if (f3rp70_phy_dump_args_parse(argc, argv, &args, errbuf, sizeof(errbuf))) {
		fprintf(err, "f3rp70-phy-dump: %s\n", errbuf);
		f3rp70_phy_dump_cli_show_help(env, err);
		return 2;
	}

	if (args.help) {
		f3rp70_phy_dump_cli_show_help(env, out);
		return 0;
	}

	if (args.list) {
		f3rp70_phy_dump_args_print_list(out);
		return 0;
	}

	if (geteuid() != 0) {
		fprintf(err, "f3rp70-phy-dump: root privileges are required\n");
		return 1;
	}

	if (uname(&uts) != 0) {
		fprintf(err, "f3rp70-phy-dump: uname failed: %s\n",
			strerror(errno));
		return 1;
	}

	for (i = 0; i < args.iface_count; i++) {
		if (__f3rp70_phy_dump_sysfs_resolve_phy(env, args.ifaces[i],
							&infos[i], errbuf,
							sizeof(errbuf))) {
			fprintf(err, "f3rp70-phy-dump: %s\n", errbuf);
			return 1;
		}
	}

	if (args.want_converter || f3rp70_phy_dump_args_want_mmd_any(&args)) {
		if (__f3rp70_phy_dump_io_ensure_device(env, uts.release,
						       errbuf, sizeof(errbuf))) {
			fprintf(err, "f3rp70-phy-dump: %s\n", errbuf);
			return 1;
		}
	}

	if (clock_gettime(CLOCK_REALTIME, &now) != 0 ||
	    !gmtime_r(&now.tv_sec, &tm_utc) ||
	    !strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ",
		      &tm_utc)) {
		fprintf(err, "f3rp70-phy-dump: cannot format UTC clock\n");
		return 1;
	}

	if (f3rp70_phy_dump_cli_read_uptime(env->proc_uptime, uptime,
					    sizeof(uptime))) {
		fprintf(err, "f3rp70-phy-dump: cannot read uptime from %s\n",
			env->proc_uptime);
		return 1;
	}

	if (f3rp70_phy_dump_cli_append(&report,
				       "meta.format=f3rp70-phy-dump-v2\n"
				       "meta.snapshot_atomic=false\n"
				       "meta.snapshot_note=Values are not an atomic snapshot taken at a single instant\n"
				       "meta.timestamp_utc=%s\n"
				       "meta.uptime_seconds=%s\n"
				       "meta.kernel_release=%s\n"
				       "meta.excluded_registers=C22:01,06,07,08,0a,0c,0d,0e,11,12,13,15,1b,1f;MMD:01:5a,02:00,02:10+,1c:04\n",
				       timestamp, uptime, uts.release)) {
		fprintf(err, "f3rp70-phy-dump: out of memory\n");
		goto out_free;
	}

	for (i = 0; i < args.iface_count; i++) {
		if (f3rp70_phy_dump_cli_collect_iface(env, &args, &infos[i],
						      &report, &value_count,
						      errbuf, sizeof(errbuf))) {
			fprintf(err, "f3rp70-phy-dump: %s\n", errbuf);
			goto out_free;
		}
	}

	if (f3rp70_phy_dump_cli_append(&report,
				       "meta.raw_register_count=%u\n"
				       "meta.complete=true\n",
				       value_count)) {
		fprintf(err, "f3rp70-phy-dump: out of memory\n");
		goto out_free;
	}

	if (fwrite(report.data, 1, report.len, out) != report.len ||
	    fflush(out) != 0 || ferror(out)) {
		fprintf(err, "f3rp70-phy-dump: failed to write report to stdout\n");
		goto out_free;
	}

	rc = 0;
out_free:
	free(report.data);
	return rc;
}

int main(int argc, char **argv)
{
	static const struct f3rp70_phy_dump_env default_env = {
		.sysfs_root = "/sys",
		.dev_path = F3RP70_PHY_DUMP_DEVICE,
		.module_root = "/lib/modules",
		.proc_uptime = "/proc/uptime",
	};

	return f3rp70_phy_dump_cli_run(&default_env, argc, argv, stdout, stderr);
}
