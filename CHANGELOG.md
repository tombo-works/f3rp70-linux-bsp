# Changelog

All notable changes to `f3rp70-linux-bsp` are documented in this file.

This project adheres to [Semantic Versioning](https://semver.org/).

## v0.1.0 (unreleased)

- Initial public release of the CIP Linux 6.12 (`v6.12.111-cip32`) Board Support Package for the Yokogawa e-RT3 F3RP70-2L (Xilinx Zynq-7000 Dual Cortex-A9).
- 12 resident F3RP70 / FA-M3 drivers organized in a 3-tier unidirectional domain hierarchy (`f3rp70-{syshw,sram,rtc,bus}`, `f3rp70-{m3sysctl,m3io,m3cpu,m3ras,m3dev,m3wdt}`, `f3rp70-{m3mcom,m3flnet}`) plus optional `f3rp70-phy-dump` diagnostic driver and standalone CLI (`tools/f3rp70-phy-dump`).
- Dual support for built-in (`=y`) and in-tree loadable module (`=m`, `intree: Y`, zero kernel taint) builds via `drivers/f3rp70/Kconfig` and `Makefile`.
- Board Device Tree (`dts/xilinx/zynq-f3rp70.dts`, including deterministic `mmc0`/`mmc1` aliases) and 5 YAML DT bindings (`dts/bindings/`).
- Mandatory Linux 6.12 kernel patches (`patches/6.12/0001-net-phy-micrel-use-8ms-flp-on-f3rp70.patch`, `0002-ipc-add-f3rp70-kernel-buffer-send.patch`), optional `PREEMPT_RT` patch hash (`rt-6.12.111-rt21.sha256`), and split kernel fragments (`configs/f3rp70-base.fragment`, `configs/f3rp70-rt.fragment`).
- Idempotent kernel integration script (`scripts/apply-to-kernel.sh`), userspace configuration examples (`userspace/{udev,modules-load.d,modprobe.d}`), and reference `boot/uEnv.txt.example`.
- Bilingual English/Japanese documentation (`README.{md,ja.md}`, `docs/{architecture,libm3-compatibility,y2038,for-developers}.{md,ja.md}`), REUSE 3.3 compliance (`REUSE.toml`), and automated CI checks.
