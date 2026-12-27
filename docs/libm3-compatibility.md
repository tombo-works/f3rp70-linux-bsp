# `libm3` Compatibility Contract (Public ABI Overview)

English | [日本語](libm3-compatibility.ja.md)

The 12 resident kernel drivers in `f3rp70-linux-bsp` preserve `/dev/m3*` character device and `ioctl` ABI compatibility with the Yokogawa F3RP70 userspace library (`libm3.so.1`, all 127 public C APIs across 8 devices) as well as direct ioctls used by standard Yokogawa utilities—providing kernel-level FA-M3 backplane feature parity with Yokogawa's official Linux 4.14 distribution (except the side PCI host for `F3UM` utility modules, which is not yet supported due to lack of verification hardware).

> **Note:** Proprietary Yokogawa userspace libraries, headers, and daemons (such as `libm3.so.1.0.2`, `libert3dgc.so`, or `ert3dgsd`) are **not** included in this BSP. Users who own a licensed F3RP70 environment must supply their own binaries separately.

## Device Nodes and Permissions

| Device Node | Driver | Recommended Mode | Primary Function |
| --- | --- | --- | --- |
| `/dev/m3sysctl` | `f3rp70-m3sysctl` | `0666` | Front LEDs, rotary/mode switches, battery/SD status, SRAM log writes (`/proc/m3log`) |
| `/dev/m3io` | `f3rp70-m3io` | `0666` | FA-M3 I/O module read/write, interrupt notifications, registers, burst DMA, SRAM store/restore |
| `/dev/m3cpu` | `f3rp70-m3cpu` | `0666` | CPU configuration, inter-CPU bidirectional signals, shared area, M-command client |
| `/dev/m3dev` | `f3rp70-m3dev` | `0666` | Internal RAM/SRAM devices, shared/common devices, link devices (`L`/`W`) |
| `/dev/m3ras` | `f3rp70-m3ras` | `0666` | Power-fail / battery-low / overheat events, LR/CPU checks, hard reset, FAIL contact output |
| `/dev/m3wdt` | `f3rp70-m3wdt` | `0666` | FA-M3 BIC watchdog (`RESET` / `HALT` / `SIG` modes, `CLOSESTOP`, disabled on probe) |
| `/dev/m3mcom` | `f3rp70-m3mcom` | `0666` | Inter-CPU M-command receiver server (`/proc/m3mcom`) |
| `/dev/m3flnet` | `f3rp70-m3flnet` | `0666` | FL-net (`F3LX02-2N`) cyclic refresh and message communication (`/proc/m3flnet`) |

On `udev`-based systems, install [userspace/udev/99-f3rp70.rules](../userspace/udev/99-f3rp70.rules) to apply the `0666` permissions automatically.

## Key ABI Compatibility Specifications

- **ARM32 little-endian ABI**: All `/dev/m3*` `ioctl` commands preserve the existing ARM32 little-endian (`long` = 4 bytes) command numbers, payload struct layouts, and copy lengths.
- **Subsystem-specific errno preservation**: Negative custom error codes (157–460 range) expected by existing userspace branches and diagnostics are preserved rather than collapsed into generic errno values.
- **Interrupt notification via SysV IPC**: `m3io`, `m3cpu`, and `m3ras` deliver interrupt events to user-supplied SysV message queues through the kernel helper `f3rp70_do_msgsnd()` (`CONFIG_SYSVIPC=y` is mandatory).
- **8 MiB SRAM partitioning**: `f3rp70-sram` exclusively owns the 8 MiB battery-backed SRAM and arbitrates the 7.5 MiB user MTD, system region, and 256 KiB persistent log ring (`/proc/m3log`).
- **Optical expansion subunit support (`F3LR01-0N`)**: Supports optical expansion Units 1–7 both at boot and on delayed subunit power-on (hot-add dynamic slot registration, `COD_SUBU` peer CPU notification, `m3mcom` table rebuild, SRAM event logging, and `M3RAS_LR_CHK` link/disconnection checks).
- **Y2038 / 64-bit `time_t` compatibility**: Static ABI audit confirmed that `libm3.so.1.0.2` has zero `time_t` / `timespec` / `timeval` / `stat` dependencies, allowing unmodified `libm3.so.1.0.2` to link and run from 64-bit `time_t` applications past 2038. See [docs/y2038.md](y2038.md).

## Kernel & Initialization Requirements

- **Built-in (`=y`) deployments**: All 12 resident drivers initialize automatically in 3-tier order before userspace starts; `/dev/m3*` nodes are ready via `devtmpfs` (`CONFIG_DEVTMPFS_MOUNT=y`).
- **Modular (`=m`) deployments**: Load modules in 3-tier order using [userspace/modules-load.d/f3rp70.conf](../userspace/modules-load.d/f3rp70.conf) and apply [userspace/udev/99-f3rp70.rules](../userspace/udev/99-f3rp70.rules). Because `libm3.so.1` opens `/dev/m3*` (except `/dev/m3wdt`) inside its shared-library constructor at process startup, ensure module loading and udev settling finish before launching applications linked against `libm3.so.1`.
