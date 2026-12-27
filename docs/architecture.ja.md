# F3RP70 Linux 6.12 ドライバアーキテクチャ

[English](architecture.md) | 日本語

`f3rp70-linux-bsp` が提供する全 13 カーネルドライバは、常駐系 12 ドライバの **3 段単方向ドメイン階層（DAG）** と、独立した 1 本の診断ドライバで構成されます。同層間の横依存および逆方向依存は禁止されており、in-tree 組込（`=y`）とモジュール（`=m`）の両方で決定論的に初期化できます。

## 3 段ドメイン階層とドライバ一覧

### Level 1: 物理ハードウェア所有層（`m3` 非依存・4 ドライバ）

| Kconfig シンボル | モジュール名 | 主な責務 |
| --- | --- | --- |
| `CONFIG_F3RP70_SYSHW` | `f3rp70-syshw` | 前面 LED（MMIO）・ロータリ/モードスイッチ（GPIO）・基板ハードウェア状態レジスタ所有 |
| `CONFIG_F3RP70_SRAM` | `f3rp70-sram` | 8 MiB バッテリバックアップ SRAM 一元所有（ユーザ MTD 7.5 MiB・システム領域・256 KiB ログリング） |
| `CONFIG_F3RP70_RTC` | `f3rp70-rtc` | PL ブリッジ経由バッテリバックアップ RTC（1970〜2069 年 UTC、64-bit `time64_t` 対応） |
| `CONFIG_F3RP70_BUS` | `f3rp70-bus` | PL/M3 バックプレーンバス・IODMAC・IRQ ルーティング・マルチ CPU 共有メモリ・光増設サブユニット（`F3LR01-0N`）検出/ホットアド・子 `platform_device` 登録 |

> **Level 1 Kconfig 前提条件**: `CONFIG_F3RP70_SRAM` は `OF && HAS_IOMEM && MTD && !MTD_PARTITIONED_MASTER`、`CONFIG_F3RP70_RTC` は `OF && HAS_IOMEM && RTC_CLASS && !RTC_INTF_DEV_UIE_EMUL` を必須とします（いずれも `configs/f3rp70-base.fragment` で無効化済み）。

### Level 2: コア M3 サブシステム層（6 ドライバ）

| Kconfig シンボル | モジュール名 | デバイス / proc | 依存先 |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_M3SYSCTL` | `f3rp70-m3sysctl` | `/dev/m3sysctl`, `/proc/m3log` | `SYSHW`, `SRAM`, `LEDS_CLASS`, `MMC` |
| `CONFIG_F3RP70_M3IO` | `f3rp70-m3io` | `/dev/m3io` | `BUS`, `SRAM`, `SYSHW`, `SYSVIPC` |
| `CONFIG_F3RP70_M3CPU` | `f3rp70-m3cpu` | `/dev/m3cpu` | `BUS`, `SYSHW`, `SYSVIPC` |
| `CONFIG_F3RP70_M3RAS` | `f3rp70-m3ras` | `/dev/m3ras` | `BUS`, `SRAM`, `SYSVIPC` |
| `CONFIG_F3RP70_M3DEV` | `f3rp70-m3dev` | `/dev/m3dev` | `BUS`, `SRAM` |
| `CONFIG_F3RP70_M3WDT` | `f3rp70-m3wdt` | `/dev/m3wdt` | `BUS` |

### Level 3: 上位通信サーバ層（2 ドライバ）

| Kconfig シンボル | モジュール名 | デバイス / proc | 依存先 |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_M3MCOM` | `f3rp70-m3mcom` | `/dev/m3mcom`, `/proc/m3mcom` | `BUS`, `M3CPU`, `M3DEV`, `M3IO`, `RTC_CLASS` |
| `CONFIG_F3RP70_M3FLNET` | `f3rp70-m3flnet` | `/dev/m3flnet`, `/proc/m3flnet` | `BUS`, `M3DEV` |

### 独立診断ドライバ（既定 `n`・1 ドライバ）

| Kconfig シンボル | モジュール名 | デバイス | 依存先 |
| --- | --- | --- | --- |
| `CONFIG_F3RP70_PHY_DUMP` | `f3rp70-phy-dump` | `/dev/f3rp70-phy-dump` | `PHYLIB`, `OF_MDIO` |

## 組込（`=y`）時の初期化順序保証

- **Level 1**: 全 4 ドライバが `module_platform_driver`（Device Tree probe、相互独立）。
- **Level 2**:
  - `m3sysctl` / `m3io` / `m3cpu` / `m3ras` は `module_platform_driver` と `-EPROBE_DEFER`＋`device_link_add()` により必要な Level 1 ドライバの準備完了を待機。
  - `m3wdt` は `f3rp70-bus` 親 probe 後に登録される子 `platform_device` により順序を保証。
  - `m3dev` はモジュール（`#ifdef MODULE`）時は `module_init`、組込（`=y`）時は `late_initcall` を使用。
- **Level 3**: `m3mcom` / `m3flnet` はモジュール（`#ifdef MODULE`）時は `module_init`、組込（`=y`）時は `late_initcall_sync` を使用。

## 必須カーネルパッチ（`patches/6.12/`）

1. `0001-net-phy-micrel-use-8ms-flp-on-f3rp70.patch`:
   - KSZ9031RNX の FLP バーストタイミングを F3RP70 実機向けの 8 ms 設定とし、ウォームリブート後のリンクアップ通信断を防止します。
2. `0002-ipc-add-f3rp70-kernel-buffer-send.patch`:
   - 既存の上流 IPC 関数を変更せず、カーネル空間バッファからユーザー指定の SysV メッセージキューへ非待機（`IPC_NOWAIT`）送信する専用ヘルパ `f3rp70_do_msgsnd()` を追加します（`m3io` / `m3cpu` / `m3ras` の割込み通知が使用）。
