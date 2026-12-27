# Changelog

All notable changes to `f3rp70-linux-bsp` are documented in this file.

This project adheres to [Semantic Versioning](https://semver.org/).

## v0.1.0-rc.3

- Add optical expansion subunit (`F3LR01-0N`) support across `f3rp70-bus`, `f3rp70-m3io`, `f3rp70-m3cpu`, and `f3rp70-m3mcom`, including boot-time scan, runtime hot-add and power-cycle re-initialization, MAF address window reuse, and stray LR interrupt storm suppression.
- Harden kernel drivers for `PREEMPT_RT` and error paths across `f3rp70-{bus,m3io,m3cpu,m3dev,m3mcom,m3flnet}`:
  - `f3rp70-bus`: remove unused read-only register export `f3rp70_bus_ras_write_alarm_status` (62 exports), change `f3rp70_bus_io_probe_stray_lr()` to return a unit bitmask, guard empty-slot I/O bounds, arbitrate BIC IODMAC channel 3 transactions, and move `iot_gen`/`iot_notifier` into `struct f3rp70_bus`.
  - `f3rp70-m3cpu`: make `wait_event_killable_timeout()` condition lock-free (`atomic_t` command sequence), switch slot mutex to `mutex_lock_killable()`, validate NULL buffers early, and normalize remote bus errors to `-166`.
  - `f3rp70-m3io`: keep storm-masked IRQs disabled on `M3IO_NOTIFY_DISABLE`, re-validate dynamic `MOD` entries under lock, normalize DMA `-EBUSY` to `-263`, and separate `has_extr`/`monitor_extr` handling.
  - `f3rp70-m3dev`: chunk large `INTNL_REL_B` user transfers in 64 KiB steps with upfront bounds and `access_ok()` checks.
  - `f3rp70-m3mcom` / `f3rp70-m3flnet`: invalidate and rebuild tables across bus rebinds, suppress empty `SPWRREQ` pulses, and preserve primary `-DMA_ERROR` status.
- Fix `f3rp70-phy-dump` CLI undefined behavior (`vsnprintf(NULL + 0)`), add in-tree module path detection and `.`/`..` argument rejection, and check `of_device_is_available()` in the driver.
- Tighten `CONFIG_F3RP70_SYSHW` / `CONFIG_F3RP70_M3SYSCTL` Kconfig dependencies, add `# CONFIG_SUSPEND is not set` to `configs/f3rp70-base.fragment` so minimal Zynq configs keep `CONFIG_PM` disabled, make `scripts/apply-to-kernel.sh` preserve `drivers/Kconfig` permissions cleanly on re-runs, update `boot/uEnv.txt.example` to use `${bootenv_drv}`, harden `.github/workflows/ci.yaml` (`concurrency`, `timeout-minutes: 15`, `workflow_dispatch`, `SYNCED_FROM` integrity checks), and update bilingual documentation (`README`, `docs/for-developers`, `docs/architecture`, `docs/libm3-compatibility`).

## v0.1.0-rc.2

- Initial public release of the CIP Linux 6.12 (`v6.12.111-cip32`) Board Support Package for the Yokogawa e-RT3 F3RP70-2L (Xilinx Zynq-7000 Dual Cortex-A9).
- 12 resident F3RP70 / FA-M3 drivers organized in a 3-tier unidirectional domain hierarchy (`f3rp70-{syshw,sram,rtc,bus}`, `f3rp70-{m3sysctl,m3io,m3cpu,m3ras,m3dev,m3wdt}`, `f3rp70-{m3mcom,m3flnet}`) plus optional `f3rp70-phy-dump` diagnostic driver and standalone CLI (`tools/f3rp70-phy-dump`).
- Dual support for built-in (`=y`) and in-tree loadable module (`=m`, `intree: Y`, zero kernel taint) builds via `drivers/f3rp70/Kconfig` and `Makefile`.
- Board Device Tree (`dts/xilinx/zynq-f3rp70.dts`, including deterministic `mmc0`/`mmc1` aliases) and 5 YAML DT bindings (`dts/bindings/`).
- Mandatory Linux 6.12 kernel patches (`patches/6.12/0001-net-phy-micrel-use-8ms-flp-on-f3rp70.patch`, `0002-ipc-add-f3rp70-kernel-buffer-send.patch`), optional `PREEMPT_RT` patch hash (`rt-6.12.111-rt21.sha256`), and split kernel fragments (`configs/f3rp70-base.fragment`, `configs/f3rp70-rt.fragment`).
- Idempotent kernel integration script (`scripts/apply-to-kernel.sh`), userspace configuration examples (`userspace/{udev,modules-load.d,modprobe.d}`), and reference `boot/uEnv.txt.example`.
- Bilingual English/Japanese documentation (`README.{md,ja.md}`, `docs/{architecture,libm3-compatibility,y2038,for-developers}.{md,ja.md}`), REUSE 3.3 compliance (`REUSE.toml`), and automated CI checks.
