#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Tombo Works
#
# Idempotently apply the F3RP70 Linux 6.12 BSP (mandatory patches, board DTS,
# and in-tree drivers/f3rp70) to a Linux 6.12 kernel source tree.
#
# Usage:
#   scripts/apply-to-kernel.sh <KERNEL_SRC_DIR> [--skip-patches]

set -euo pipefail

usage() {
	cat >&2 <<'EOF'
Usage: scripts/apply-to-kernel.sh <KERNEL_SRC_DIR> [--skip-patches]

Options:
  --skip-patches   Skip applying patches/6.12/*.patch (apply DTS and drivers only)
  -h, --help       Show this help message
EOF
}

SKIP_PATCHES=0
KERNEL_DIR=""

while [ "$#" -gt 0 ]; do
	case "$1" in
		--skip-patches)
			SKIP_PATCHES=1
			shift
			;;
		-h|--help)
			usage
			exit 0
			;;
		-*)
			echo "apply-to-kernel.sh: unknown option: $1" >&2
			usage
			exit 2
			;;
		*)
			if [ -n "$KERNEL_DIR" ]; then
				echo "apply-to-kernel.sh: unexpected extra argument: $1" >&2
				usage
				exit 2
			fi
			KERNEL_DIR="$1"
			shift
			;;
	esac
done

if [ -z "$KERNEL_DIR" ]; then
	echo "apply-to-kernel.sh: <KERNEL_SRC_DIR> is required" >&2
	usage
	exit 2
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BSP_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
KERNEL_DIR="$(cd "$KERNEL_DIR" && pwd)"

# Validate target kernel tree structure
for req in "drivers/Kconfig" "drivers/Makefile" "arch/arm/boot/dts/xilinx/Makefile"; do
	if [ ! -f "$KERNEL_DIR/$req" ]; then
		echo "apply-to-kernel.sh: missing required kernel file: $KERNEL_DIR/$req" >&2
		exit 1
	fi
done

# 1. Apply mandatory kernel patches (idempotent, zero fuzz)
if [ "$SKIP_PATCHES" -eq 0 ]; then
	shopt -s nullglob
	patches=("$BSP_DIR"/patches/6.12/*.patch)
	shopt -u nullglob
	if [ "${#patches[@]}" -gt 0 ]; then
		mapfile -t sorted_patches < <(printf '%s\n' "${patches[@]}" | LC_ALL=C sort)
		pending_patches=()
		for p in "${sorted_patches[@]}"; do
			pname="$(basename "$p")"
			if patch -d "$KERNEL_DIR" -p1 -R --dry-run --fuzz=0 --force --silent < "$p" >/dev/null 2>&1; then
				echo "[apply-to-kernel] patch already applied, skipping: $pname"
			else
				if ! patch -d "$KERNEL_DIR" -p1 --dry-run --fuzz=0 --forward --silent < "$p" >/dev/null 2>&1; then
					echo "apply-to-kernel.sh: preflight dry-run failed for patch: $pname" >&2
					exit 1
				fi
				pending_patches+=("$p")
			fi
		done
		for p in "${pending_patches[@]}"; do
			pname="$(basename "$p")"
			echo "[apply-to-kernel] applying patch: $pname"
			patch -d "$KERNEL_DIR" -p1 --fuzz=0 --forward < "$p"
		done
	fi
else
	echo "[apply-to-kernel] skipping patches (--skip-patches)"
fi

# 2. Copy board DTS and wire arch/arm/boot/dts/xilinx/Makefile
DTS_SRC="$BSP_DIR/dts/xilinx/zynq-f3rp70.dts"
DTS_DST="$KERNEL_DIR/arch/arm/boot/dts/xilinx/zynq-f3rp70.dts"
DTS_MK="$KERNEL_DIR/arch/arm/boot/dts/xilinx/Makefile"

if [ ! -f "$DTS_SRC" ]; then
	echo "apply-to-kernel.sh: missing BSP DTS: $DTS_SRC" >&2
	exit 1
fi

cp "$DTS_SRC" "$DTS_DST"
if ! grep -Fq "zynq-f3rp70.dtb" "$DTS_MK"; then
	# shellcheck disable=SC2016
	printf '\ndtb-$(CONFIG_ARCH_ZYNQ) += zynq-f3rp70.dtb\n' >> "$DTS_MK"
	echo "[apply-to-kernel] added zynq-f3rp70.dtb to arch/arm/boot/dts/xilinx/Makefile"
else
	echo "[apply-to-kernel] zynq-f3rp70.dtb already present in arch/arm/boot/dts/xilinx/Makefile"
fi

# 3. Sync in-tree drivers/f3rp70/ and wire drivers/Kconfig + drivers/Makefile
DRV_SRC="$BSP_DIR/drivers/f3rp70"
DRV_DST="$KERNEL_DIR/drivers/f3rp70"
if [ ! -d "$DRV_SRC" ]; then
	echo "apply-to-kernel.sh: missing BSP drivers directory: $DRV_SRC" >&2
	exit 1
fi

rm -rf "$DRV_DST"
cp -R "$DRV_SRC" "$DRV_DST"
echo "[apply-to-kernel] synced drivers/f3rp70/"

KCONFIG_LINE='source "drivers/f3rp70/Kconfig"'
DRV_KCONFIG="$KERNEL_DIR/drivers/Kconfig"
if ! grep -Fq "$KCONFIG_LINE" "$DRV_KCONFIG"; then
	if grep -q '^endmenu$' "$DRV_KCONFIG"; then
		tmp_kconfig="$(mktemp "$KERNEL_DIR/drivers/.Kconfig.f3rp70.XXXXXX")"
		trap 'rm -f "${tmp_kconfig:-}"' EXIT
		awk -v ins="$KCONFIG_LINE" '
			{ lines[NR] = $0; if ($0 == "endmenu") last_end = NR }
			END {
				for (i = 1; i <= NR; i++) {
					if (i == last_end) {
						print ""
						print ins
						print ""
					}
					print lines[i]
				}
			}
		' "$DRV_KCONFIG" > "$tmp_kconfig"
		chmod --reference="$DRV_KCONFIG" "$tmp_kconfig"
		mv "$tmp_kconfig" "$DRV_KCONFIG"
		tmp_kconfig=""
		trap - EXIT
	else
		printf '\n%s\n' "$KCONFIG_LINE" >> "$DRV_KCONFIG"
	fi
	echo "[apply-to-kernel] wired drivers/f3rp70/Kconfig in drivers/Kconfig"
else
	echo "[apply-to-kernel] drivers/f3rp70/Kconfig already wired in drivers/Kconfig"
fi

MAKEFILE_LINE='obj-y += f3rp70/'
DRV_MAKEFILE="$KERNEL_DIR/drivers/Makefile"
if ! grep -Eq '^[[:space:]]*obj-.*f3rp70/' "$DRV_MAKEFILE"; then
	printf '\n%s\n' "$MAKEFILE_LINE" >> "$DRV_MAKEFILE"
	echo "[apply-to-kernel] wired drivers/f3rp70/ in drivers/Makefile"
else
	echo "[apply-to-kernel] drivers/f3rp70/ already wired in drivers/Makefile"
fi

echo "[apply-to-kernel] done: $KERNEL_DIR"
