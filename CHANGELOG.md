# Changelog

All notable changes to `f3rp70-linux-bsp` are documented in this file.

This project adheres to [Semantic Versioning](https://semver.org/).

## v0.1.1

- `f3rp70-rtc`: use an independent per-transfer 100 ms poll budget (`readl_poll_timeout`) instead of a shared wall-clock deadline to prevent spurious sticky faults under `PREEMPT_RT` preemption.
- `f3rp70-sram`: delegate `user sram` (`mtd1`, 7.5 MiB) partition registration to standard kernel `ofpart` (`depends on MTD_OF_PARTS`, fail-closed if partitions are absent) and write SRAM log ring payloads before advancing the cursor to harden against power loss.
- `f3rp70-m3io`: normalize invalid interrupt notification parameters to `-F3RP70_M3IO_ERR_BAD_PARAM` (`-260`) and fold `struct f3rp70_m3io_irq_message` / `F3RP70_M3IO_MSGTYPE` into `f3rp70_m3io_uapi.h`.
- `f3rp70-m3sysctl`: unregister LED class devices before clearing SD1/SD2 indicators on driver removal, defer resource/parent device release to the final `kref` drop, and consolidate driver locking.
- `f3rp70-m3wdt`: track watchdog countdown using actual `ktime_get_raw()` (`CLOCK_MONOTONIC_RAW`) elapsed milliseconds with sub-millisecond remainder carry-over.
- `f3rp70-m3mcom` / `f3rp70-m3flnet`: wake server and refresh threads immediately when polling periods are shortened (`period_gen`, including `ticks4mcmdsrv` sysfs) and simplify internal command/transfer helpers.
- `f3rp70-bus` / `f3rp70-m3cpu` / `f3rp70-m3ras` / `f3rp70-m3dev` / `f3rp70-phy-dump`: streamline internal abstractions and `f3rp70-phy-dump` CLI output formatting (`open_memstream()`) while preserving full 4.14 `libm3` ABI compatibility and runtime safety invariants (regression-verified on F3RP70-2L hardware).

## v0.1.0

- Initial public release of the CIP Linux 6.12 (`v6.12.111-cip32`) Board Support Package for the Yokogawa e-RT3 F3RP70-2L (Xilinx Zynq-7000 Dual Cortex-A9).
- 12 resident F3RP70 / FA-M3 drivers organized in a 3-tier unidirectional domain hierarchy (`f3rp70-{syshw,sram,rtc,bus}`, `f3rp70-{m3sysctl,m3io,m3cpu,m3ras,m3dev,m3wdt}`, `f3rp70-{m3mcom,m3flnet}`) plus optional `f3rp70-phy-dump` diagnostic driver and standalone CLI (`tools/f3rp70-phy-dump`), hardened for `PREEMPT_RT` concurrency, bounded transfers, and safe error handling.
- Optical expansion subunit (`F3LR01-0N`) support across `f3rp70-bus`, `f3rp70-m3io`, `f3rp70-m3cpu`, and `f3rp70-m3mcom`, including boot-time scan, runtime hot-add and power-cycle re-initialization, MAF address window reuse, and stray LR interrupt storm suppression.
- Dual support for built-in (`=y`) and in-tree loadable module (`=m`, `intree: Y`, zero kernel taint) builds via `drivers/f3rp70/Kconfig` and `Makefile`.
- Board Device Tree (`dts/xilinx/zynq-f3rp70.dts`, including deterministic `mmc0`/`mmc1` aliases) and 5 YAML DT bindings (`dts/bindings/`).
- Mandatory Linux 6.12 kernel patches (`patches/6.12/0001-net-phy-micrel-use-8ms-flp-on-f3rp70.patch`, `0002-ipc-add-f3rp70-kernel-buffer-send.patch`), optional `PREEMPT_RT` patch hash (`rt-6.12.111-rt21.sha256`), and split kernel fragments (`configs/f3rp70-base.fragment` with `CONFIG_PM`/`CONFIG_SUSPEND` explicitly disabled, and `configs/f3rp70-rt.fragment`).
- Idempotent kernel integration script (`scripts/apply-to-kernel.sh`), userspace configuration examples (`userspace/{udev,modules-load.d,modprobe.d}`), and SD1/SD2-agnostic reference `boot/uEnv.txt.example` (`${bootenv_drv}`).
- Bilingual English/Japanese documentation (`README.{md,ja.md}`, `docs/{architecture,libm3-compatibility,y2038,for-developers}.{md,ja.md}`), REUSE 3.3 compliance (`REUSE.toml`), `SYNCED_FROM` integrity manifest, and automated GitHub Actions CI checks.
