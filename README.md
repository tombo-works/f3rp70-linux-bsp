# f3rp70-linux-bsp

[![CI](https://github.com/tombo-works/f3rp70-linux-bsp/actions/workflows/ci.yaml/badge.svg)](https://github.com/tombo-works/f3rp70-linux-bsp/actions/workflows/ci.yaml)
[![License: GPL-2.0-only](https://img.shields.io/badge/License-GPL--2.0--only-blue.svg)](LICENSE)

English | [日本語](README.ja.md)

Open-source **[CIP Linux](https://www.cip-project.org/) 6.12 LTS Board Support Package (BSP)** for the **Yokogawa e-RT3 F3RP70-2L** general-purpose OS-compatible CPU module ([Yokogawa e-RT3 CPU module page](https://www.yokogawa.com/solutions/products-and-services/control/control-devices/real-time-os-based-machine-controllers/ert3-products/ert3-products-cpu/), Xilinx Zynq-7000 Dual 32-bit ARM Cortex-A9 @ 866 MHz, VFPv3-D32 / NEON).

This BSP implements kernel driver functionality equivalent to Yokogawa's official Linux 4.14 (Ubuntu) distribution for FA-M3 backplane modules—covering all 8 `/dev/m3*` devices (`libm3.so` full 127 C APIs), digital/analog I/O, high-speed DMA/DPRAM, multi-CPU communication, M-command server, FL-net, expansion subunits, RAS/WDT, and battery-backed SRAM/RTC—and supplies shared kernel drivers, Device Tree sources, mandatory Linux 6.12 patches, and kernel configuration fragments to upper OS projects:

- **[`nerves_system_f3rp70`](https://github.com/tombo-works/nerves_system_f3rp70)**: Nerves 2 / Elixir system (monolithic `=y` built-in drivers, A/B OTA, Y2038 ready).
- **[`f3rp70-debian`](https://github.com/tombo-works/f3rp70-debian)**: Debian 13 (`trixie`, `armhf` / `t64`) evaluation and reference SD image builder (in-tree `=m` loadable modules, OverlayFS read-only protection).

## Supported Base Kernel

- **Base CIP kernel**: `linux-cip` `v6.12.111-cip32` (commit `f721d8d6df5972522a35438cf356d6a41836aff1`)
- **Optional `PREEMPT_RT`**:
  - For RT builds, download and verify the official RT patch listed in [patches/6.12/rt-6.12.111-rt21.sha256](patches/6.12/rt-6.12.111-rt21.sha256) (`patch-6.12.111-rt21.patch.xz`) and merge `configs/f3rp70-rt.fragment` (the upstream RT patch body is not bundled).
  - For non-RT builds, skip the external RT patch and merge only `configs/f3rp70-base.fragment`.

## Repository Layout

| Path | Description |
| --- | --- |
| `configs/f3rp70-base.fragment` | Mandatory F3RP70 board kernel configuration fragment (OS/RT independent) |
| `configs/f3rp70-rt.fragment` | Optional `PREEMPT_RT` delta fragment |
| `dts/xilinx/zynq-f3rp70.dts` | F3RP70-2L board Device Tree (including `mmc0`/`mmc1` aliases) |
| `dts/bindings/` | 5 YAML Device Tree bindings (`GPL-2.0-only OR BSD-2-Clause`) |
| `patches/6.12/` | 2 mandatory kernel patches (KSZ9031 8 ms FLP, F3RP70 SysV IPC send helper) + optional RT patch SHA-256 |
| `drivers/f3rp70/` | All 13 kernel drivers (12 resident + 1 optional diagnostic) with in-tree `Kconfig` / `Makefile` (`=y` and `=m`) |
| `tools/f3rp70-phy-dump/` | Standalone diagnostic CLI `f3rp70-phy-dump` (C source, `Makefile`, bash/zsh completions) |
| `userspace/udev/99-f3rp70.rules` | udev rules example for `/dev/m3*` (`0666`) and `/dev/rtc` |
| `userspace/modules-load.d/f3rp70.conf` | 3-tier module load order example for modular (`=m`) deployments |
| `userspace/modprobe.d/f3rp70.conf` | Module options example (`options f3rp70-rtc allow_set_time=1`) |
| `boot/uEnv.txt.example` | Reference `uEnv.txt` and recommended `bootargs` for factory QSPI U-Boot |
| `scripts/apply-to-kernel.sh` | Idempotent integration script for a Linux 6.12 source tree |
| `docs/` | [Architecture](docs/architecture.md) / [libm3 Compatibility](docs/libm3-compatibility.md) / [Y2038 Guide](docs/y2038.md) / [Developer Guide](docs/for-developers.md) |
| `VERSION` / `SYNCED_FROM` | Semantic version and deterministic export SHA-256 manifest |

## Quick Start

```bash
# Run from the f3rp70-linux-bsp repository root
# 1. (Optional, RT ON only) Download, verify, and apply the upstream PREEMPT_RT patch
#    curl -LO https://cdn.kernel.org/pub/linux/kernel/projects/rt/6.12/older/patch-6.12.111-rt21.patch.xz
#    sha256sum -c patches/6.12/rt-6.12.111-rt21.sha256
#    xzcat patch-6.12.111-rt21.patch.xz | patch -d <KERNEL_SRC_DIR> -p1 --fuzz=0

# 2. Idempotently apply mandatory patches, board DTS, and in-tree drivers/f3rp70
./scripts/apply-to-kernel.sh <KERNEL_SRC_DIR>

# 3. Generate a Zynq-only base .config and merge F3RP70 fragments
cd <KERNEL_SRC_DIR>
printf 'CONFIG_ARCH_ZYNQ=y\n' > .config
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- olddefconfig
ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- scripts/kconfig/merge_config.sh -m .config \
    /path/to/f3rp70-linux-bsp/configs/f3rp70-base.fragment
# Add configs/f3rp70-rt.fragment as well for PREEMPT_RT builds
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- olddefconfig
```

### Selecting `CONFIG_F3RP70_*` for Upper OS Builds

- **Built-in (`=y`, e.g. `nerves_system_f3rp70`)**:
  - Enable all 12 resident drivers as `=y`. Initialization order is guaranteed across 3 tiers: Level 1 (`device_initcall`) → Level 2 (`device_initcall` + `EPROBE_DEFER` / `m3dev`: `late_initcall`) → Level 3 (`late_initcall_sync`).
  - Pass `f3rp70_rtc.allow_set_time=1` in kernel `bootargs` to allow writing to `/dev/rtc0`.
- **In-tree loadable modules (`=m`, e.g. `f3rp70-debian`)**:
  - Enable all 12 resident drivers as `=m`. Because they are wired under `drivers/f3rp70/`, every `.ko` reports `intree: Y` with zero kernel taint (`/proc/sys/kernel/tainted = 0`).
  - Install `userspace/udev/99-f3rp70.rules`, `userspace/modules-load.d/f3rp70.conf`, and `userspace/modprobe.d/f3rp70.conf`.
- **Optional diagnostic driver (`CONFIG_F3RP70_PHY_DUMP`)**:
  - Disabled (`n`) by default. Enable as `=m` or `=y` when Ethernet PHY diagnostics are needed, and cross-compile the CLI with `make -C tools/f3rp70-phy-dump CC=arm-linux-gnueabihf-gcc` (enables 64-bit `time_t` flags `-D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64` by default; see [docs/for-developers.md](docs/for-developers.md) for full cross-build flags). When built as `=m`, load it manually with `sudo modprobe f3rp70-phy-dump` (`/dev/f3rp70-phy-dump` is root read-only `0400`).

For standalone cross-build verification, porting checklists (`multi_v7_defconfig` caveats, `vmalloc=512M`, `CONFIG_PM=n`), and contribution guidelines, see [docs/for-developers.md](docs/for-developers.md).

## Documentation

- [docs/architecture.md](docs/architecture.md) — 3-tier unidirectional driver hierarchy, Kconfig dependencies, and mandatory patches
- [docs/libm3-compatibility.md](docs/libm3-compatibility.md) — `/dev/m3*` device nodes, ABI contract, and `libm3.so` boundary
- [docs/y2038.md](docs/y2038.md) — 64-bit `time_t` (`time64`) and battery-backed RTC (1970–2069 UTC) guide
- [docs/for-developers.md](docs/for-developers.md) — Standalone 4-quadrant cross-builds, OS porting checklist, and maintenance flow

## Limitations

- **Verified hardware**: Verified on **F3RP70-2L** (`zynq-f3rp70.dtb`). Other variants such as `F3RP70-1R` are unverified.
- **Zynq-only base defconfig required**: Do not merge onto `multi_v7_defconfig`, as unrelated SoCs force `CONFIG_PM=y` (`CONFIG_PM`, `CONFIG_CPU_IDLE`, and `CONFIG_CPUFREQ_DT` must remain disabled).
- **Non-RT verification scope**: Non-RT (`RT OFF`) configurations are verified via standalone cross-compilation (`=y` and `=m`, `W=1 -Werror` clean); hardware boot verification has been performed with `PREEMPT_RT` enabled.
- **Factory QSPI NOR protection & MTD map**: **Never erase or write to the factory QSPI NOR flash**—it holds the non-redistributable factory `BOOT.BIN` (FSBL, FPGA bitstream, and U-Boot) and board MAC/model data, and corrupting it can brick the module. In `zynq-f3rp70.dts`, only the trailing 64 KiB is exposed read-only as `/dev/mtd2` (`reserved`, with `CONFIG_MTD_SPI_NOR_SWP_KEEP=y` and `CONFIG_MTD_PARTITIONED_MASTER=n` keeping the `BOOT.BIN` region unexposed); `/dev/mtd0` is the 256 MiB parallel NOR (`user`), and `/dev/mtd1` is the 7.5 MiB battery-backed user SRAM (`user sram`).
- **SD cards**: Factory QSPI U-Boot is never modified. Use full-size SD cards (avoid microSD-to-SD adapters) for reliable long-term operation.
- **Side PCI connector (PCI host for `F3UM13-2N` 8-port RS-232C utility module)**: Not yet supported. We intend to support it, but do not currently have access to a physical `F3UM13-2N` module for hardware verification; hardware loans or testing collaboration via [GitHub Issues](https://github.com/tombo-works/f3rp70-linux-bsp/issues) are warmly welcome.
- **Internal buses only**: F3RP70-2L exposes no external user GPIO, I2C, or SPI pin headers (use FA-M3 I/O modules via `/dev/m3io`; avoid unintended writes to `/dev/i2c-1`; `SPI0` / `spi1.0` is unbound by default).

## Proprietary Binaries

This BSP contains **only open-source kernel drivers, Device Tree files, patches, and helper scripts**. It does **not** include or redistribute any proprietary Yokogawa userspace libraries, headers, daemons, or utilities (such as `libm3.so`, `libert3dgc.so`, or `ert3dgsd`). Userspace compatibility relies on the public `/dev/m3*` ioctl ABI; see [docs/libm3-compatibility.md](docs/libm3-compatibility.md).

## License

- Default repository license: `GPL-2.0-only` ([LICENSE](LICENSE), [LICENSES/GPL-2.0-only.txt](LICENSES/GPL-2.0-only.txt))
- `drivers/f3rp70/f3rp70-rtc/`: `GPL-2.0-or-later` ([LICENSES/GPL-2.0-or-later.txt](LICENSES/GPL-2.0-or-later.txt))
- `dts/bindings/**/*.yaml`: `GPL-2.0-only OR BSD-2-Clause` ([LICENSES/BSD-2-Clause.txt](LICENSES/BSD-2-Clause.txt))

See [REUSE.toml](REUSE.toml) and per-file SPDX headers for complete attribution.

## Disclaimer & Trademarks

- This is an independent, unofficial open-source project maintained by Tombo Works and is **not** affiliated with, endorsed by, sponsored by, or supported by Yokogawa Electric Corporation. Please do not contact Yokogawa Electric Corporation for support regarding this project.
- This software and documentation are provided "AS IS", without warranty of any kind, express or implied. Users are solely responsible for validating suitability and safety before deploying on physical equipment.
- "Yokogawa", "FA-M3", and "e-RT3" are trademarks or registered trademarks of Yokogawa Electric Corporation. "Linux" is the registered trademark of Linus Torvalds. "Debian" is the registered trademark of Software in the Public Interest, Inc. Other company and product names mentioned are trademarks or registered trademarks of their respective owners.
