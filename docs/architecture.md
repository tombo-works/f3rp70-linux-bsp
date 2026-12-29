# F3RP70 Linux 6.12 Driver Architecture

English | [日本語](architecture.ja.md)

The 13 kernel drivers provided by `f3rp70-linux-bsp` consist of **12 resident drivers organized in a 3-tier unidirectional domain hierarchy (DAG)** plus **1 optional standalone diagnostic driver**. Horizontal dependencies within the same tier and reverse dependencies are prohibited, allowing deterministic initialization for both built-in (`=y`) and in-tree module (`=m`) builds.

## 3-Tier Domain Hierarchy and Driver Inventory

### Level 1: Physical Hardware Owners (`m3`-independent, 4 drivers)

| Kconfig Symbol | Module Name | Primary Responsibility |
| --- | --- | --- |
| `CONFIG_F3RP70_SYSHW` | `f3rp70-syshw` | Front-panel LEDs (MMIO), rotary/mode switches (GPIO), board hardware status registers |
| `CONFIG_F3RP70_SRAM` | `f3rp70-sram` | Exclusive owner of 8 MiB battery-backed SRAM (7.5 MiB user MTD, system area, 256 KiB log ring) |
| `CONFIG_F3RP70_RTC` | `f3rp70-rtc` | PL-bridged battery-backed RTC (1970–2069 UTC, 64-bit `time64_t`) |
| `CONFIG_F3RP70_BUS` | `f3rp70-bus` | PL/M3 backplane bus, IODMAC, IRQ routing, multi-CPU shared memory, subunit scan/hot-add, child platform device registration |

> **Level 1 Kconfig prerequisites**: `CONFIG_F3RP70_SRAM` requires `OF && HAS_IOMEM && MTD && MTD_OF_PARTS && !MTD_PARTITIONED_MASTER`, and `CONFIG_F3RP70_RTC` requires `OF && HAS_IOMEM && RTC_CLASS && !RTC_INTF_DEV_UIE_EMUL` (`MTD_OF_PARTS=y` is enabled, and both `MTD_PARTITIONED_MASTER` and `RTC_INTF_DEV_UIE_EMUL` are disabled in `configs/f3rp70-base.fragment`).

### Level 2: Core M3 Subsystem (6 drivers)

| Kconfig Symbol | Module Name | Device / proc | Dependencies |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_M3SYSCTL` | `f3rp70-m3sysctl` | `/dev/m3sysctl`, `/proc/m3log` | `SYSHW`, `SRAM`, `LEDS_CLASS`, `MMC` |
| `CONFIG_F3RP70_M3IO` | `f3rp70-m3io` | `/dev/m3io` | `BUS`, `SRAM`, `SYSHW`, `SYSVIPC` |
| `CONFIG_F3RP70_M3CPU` | `f3rp70-m3cpu` | `/dev/m3cpu` | `BUS`, `SYSHW`, `SYSVIPC` |
| `CONFIG_F3RP70_M3RAS` | `f3rp70-m3ras` | `/dev/m3ras` | `BUS`, `SRAM`, `SYSVIPC` |
| `CONFIG_F3RP70_M3DEV` | `f3rp70-m3dev` | `/dev/m3dev` | `BUS`, `SRAM` |
| `CONFIG_F3RP70_M3WDT` | `f3rp70-m3wdt` | `/dev/m3wdt` | `BUS` |

### Level 3: Upper Communication Servers (2 drivers)

| Kconfig Symbol | Module Name | Device / proc | Dependencies |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_M3MCOM` | `f3rp70-m3mcom` | `/dev/m3mcom`, `/proc/m3mcom` | `BUS`, `M3CPU`, `M3DEV`, `M3IO`, `RTC_CLASS` |
| `CONFIG_F3RP70_M3FLNET` | `f3rp70-m3flnet` | `/dev/m3flnet`, `/proc/m3flnet` | `BUS`, `M3DEV` |

### Optional Diagnostic Driver (default `n`, 1 driver)

| Kconfig Symbol | Module Name | Device | Dependencies |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_PHY_DUMP` | `f3rp70-phy-dump` | `/dev/f3rp70-phy-dump` | `PHYLIB`, `OF_MDIO` |

## Initialization Order Guarantee for Built-in (`=y`) Builds

- **Level 1**: All 4 drivers use `module_platform_driver` (Device Tree probe, mutually independent).
- **Level 2**:
  - `m3sysctl`, `m3io`, `m3cpu`, and `m3ras` bind to child `platform_device` instances registered by their Level 1 parent (`f3rp70-syshw` or `f3rp70-bus`) and wait for additional Level 1 providers via `-EPROBE_DEFER` and `device_link_add()`.
  - `m3wdt` is instantiated as a child `platform_device` registered by `f3rp70-bus` during parent probe.
  - `m3dev` uses `module_init` when built as a module (`#ifdef MODULE`) and `late_initcall` when built into the kernel (`=y`).
- **Level 3**: `m3mcom` and `m3flnet` use `module_init` when built as modules (`#ifdef MODULE`) and `late_initcall_sync` when built into the kernel (`=y`).

## Mandatory Kernel Patches (`patches/6.12/`)

1. `0001-net-phy-micrel-use-8ms-flp-on-f3rp70.patch`:
   - **Why this patch is needed**: Upstream Linux (`drivers/net/phy/micrel.c`, `ksz9031_center_flp_timing()`) changes the KSZ9031RNX Fast Link Pulse (FLP) burst timing from the device default **8 ms** to **16 ms** (MMD 0 reg 4/3 = `0x0006`/`0x1A80`) per Microchip Errata DS80000692D Item 5. On F3RP70-2L hardware, however, the upstream 16 ms setting caused intermittent silent traffic loss after warm reboots (link up at 1 Gbps Full, zero RX packets / ARP failure) on both `eth0` and `eth1`. Setting the FLP timing back to the PHY's default **8 ms** (`0x0003`/`0x4000`) eliminated the issue across 30/30 consecutive warm reboots per interface in the same test setup.
   - **Trade-off & troubleshooting**: This is an F3RP70-specific practical policy rather than a general override of Microchip's erratum guidance. As noted in DS80000692D Item 5, 8 ms FLP timing can cause auto-negotiation delays or link failures with certain link-partner switches; if you encounter link-negotiation trouble with a specific switch, this patch is the first place to isolate and test.
2. `0002-ipc-add-f3rp70-kernel-buffer-send.patch`:
   - Adds the dedicated non-blocking (`IPC_NOWAIT`) helper `f3rp70_do_msgsnd()` to deliver interrupt notifications from kernel buffers into user-specified SysV message queues (`m3io`, `m3cpu`, `m3ras`) without modifying existing upstream IPC functions.
