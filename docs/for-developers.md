# Developer & Porting Guide (`f3rp70-linux-bsp`)

English | [日本語](for-developers.ja.md)

This guide explains how to run standalone cross-compilation checks on `f3rp70-linux-bsp`, integrate the BSP into custom Linux distributions (Yocto, Buildroot, or custom rootfs builders), and report issues or propose changes.

## Standalone Cross-Build Verification

You can build and validate all 13 drivers (`=y` and `=m`, RT ON and RT OFF) against a clean `linux-cip` `v6.12.111-cip32` tree on an Ubuntu 24.04 (`x86_64`) host:

```bash
# 1. Fetch linux-cip v6.12.111-cip32 (commit f721d8d6df5972522a35438cf356d6a41836aff1)
git clone --branch v6.12.111-cip32 --depth 1 \
    https://git.kernel.org/pub/scm/linux/kernel/git/cip/linux-cip.git linux-src

# 2. (Optional, RT ON) Download and verify patch-6.12.111-rt21.patch.xz, then apply
sha256sum -c patches/6.12/rt-6.12.111-rt21.sha256
xzcat patch-6.12.111-rt21.patch.xz | patch -d linux-src -p1 --fuzz=0

# 3. Apply F3RP70 BSP patches, board DTS, and in-tree drivers/f3rp70
./scripts/apply-to-kernel.sh linux-src

# 4. Merge a Zynq-only base defconfig with BSP fragments (add ../configs/f3rp70-rt.fragment for RT ON),
#    enable all 13 F3RP70 drivers (=m for modules, or --enable for =y built-in), and resolve with olddefconfig
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout xilinx_zynq_defconfig
(
  cd linux-src
  ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- ./scripts/kconfig/merge_config.sh -m -O ../kout \
      ../kout/.config ../configs/f3rp70-base.fragment
  for sym in F3RP70_SYSHW F3RP70_SRAM F3RP70_RTC F3RP70_BUS \
             F3RP70_M3SYSCTL F3RP70_M3IO F3RP70_M3CPU F3RP70_M3RAS \
             F3RP70_M3DEV F3RP70_M3WDT F3RP70_M3MCOM F3RP70_M3FLNET \
             F3RP70_PHY_DUMP; do
    ./scripts/config --file ../kout/.config --module "$sym"
  done
)
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout olddefconfig

# 5. Build zImage, DTB, and verify strict W=1 -Werror on drivers/f3rp70/
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout -j"$(nproc)" \
    zImage xilinx/zynq-f3rp70.dtb modules
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout -j"$(nproc)" \
    W=1 KCFLAGS=-Werror drivers/f3rp70/
```

### Cross-Building the `f3rp70-phy-dump` Diagnostic CLI

```bash
make -C tools/f3rp70-phy-dump \
    CC=arm-linux-gnueabihf-gcc \
    UAPI_DIR="$PWD/drivers/f3rp70/f3rp70-phy-dump" \
    CFLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64"
```

Verify NEON and 64-bit `time_t` symbols with `readelf -A` and `readelf --dyn-syms -W`.

## Porting Checklist for Custom Upper OS Distributions

When integrating `f3rp70-linux-bsp` into Yocto, Buildroot, or another Linux builder:

- **Use a Zynq-only base `.config`**: Never start from `multi_v7_defconfig`, because other ARMv7 SoCs force `CONFIG_PM=y`. Verify after `olddefconfig` that `# CONFIG_PM is not set`, `# CONFIG_CPU_IDLE is not set`, and `# CONFIG_CPUFREQ_DT is not set` remain intact.
- **Keep `vmalloc=512M` in `bootargs`**: Required to map the onboard 256 MiB parallel NOR flash safely alongside 1 GiB DDR3 SDRAM.
- **Keep `CONFIG_LOG_BUF_SHIFT=17` (128 KiB)**: Prevents boot-time `printk messages dropped` on serial console (`ttyPS0,115200`).
- **Deterministic SD slot mapping**: `dts/xilinx/zynq-f3rp70.dts` defines `mmc0 = &sdhci1` (front SD1 → `/dev/mmcblk0`) and `mmc1 = &sdhci0` (internal SD2 → `/dev/mmcblk1`), matching factory QSPI U-Boot.
- **Two independent watchdogs**: The Zynq PS Cadence WDT (`/dev/watchdog0`) is independent of the FA-M3 BIC WDT (`/dev/m3wdt`, disabled by default on probe). Choose `CONFIG_WATCHDOG_NOWAYOUT` per upper OS policy (`=y` for Nerves `nerves_heart`, `=n` for general Debian maintenance).
- **RTC write permission and Y2038 boot sync**: Pass `f3rp70_rtc.allow_set_time=1` (`=y`) or install `userspace/modprobe.d/f3rp70.conf` (`=m`), and run 64-bit `hwclock --hctosys --utc` during early boot (see [docs/y2038.md](y2038.md)).

## Synchronization Model & Contributions

- **Deterministic sync (`SYNCED_FROM`)**: This public BSP repository is exported deterministically from the upstream F3RP70 driver development and hardware verification tree; `SYNCED_FROM` records the source commit, base CIP kernel commit, and SHA-256 of every file.
- **Quality standards**: All kernel C/H files adhere to Linux `checkpatch.pl --strict`, the 3-tier unidirectional domain hierarchy (see [docs/architecture.md](architecture.md)), `W=1 KCFLAGS=-Werror`, `shellcheck`, and REUSE 3.3 SPDX attribution.
- **Issues & PRs**: Bug reports, hardware observations on additional F3RP70 variants, and pull requests are welcome on [GitHub](https://github.com/tombo-works/f3rp70-linux-bsp). Accepted changes are integrated and verified on hardware in the upstream development tree before being exported back here so `SYNCED_FROM` remains consistent.
