# f3rp70-linux-bsp

[![CI](https://github.com/tombo-works/f3rp70-linux-bsp/actions/workflows/ci.yaml/badge.svg)](https://github.com/tombo-works/f3rp70-linux-bsp/actions/workflows/ci.yaml)
[![License: GPL-2.0-only](https://img.shields.io/badge/License-GPL--2.0--only-blue.svg)](LICENSE)

[English](README.md) | 日本語

横河電機 **e-RT3 F3RP70-2L** 汎用OS対応CPUモジュール（[横河電機 汎用OS対応CPUモジュール製品ページ](https://www.yokogawa.co.jp/solutions/products-and-services/control/control-devices/real-time-os-controller/rtos-cpu/rtos-osfree-cpu/)、Xilinx Zynq-7000 Dual 32-bit ARM Cortex-A9 @ 866 MHz, VFPv3-D32 / NEON）向けのオープンソース **[CIP Linux](https://www.cip-project.org/) 6.12 LTS 公開 BSP**（Board Support Package）です。

横河電機公式 Linux 4.14（Ubuntu 向け）が対応する FA-M3 バックプレーン関連のカーネル機能（全 8 `/dev/m3*` デバイス・`libm3.so` 全 127 C API・デジタル/アナログ I/O・高速 DMA/DPRAM・マルチ CPU 連携・M コマンドサーバ・FL-net・増設ユニット・RAS/WDT・バッテリバックアップ SRAM/RTC 等）と同等水準の機能を実装しており、複数の上位 OS プロジェクトへ共通のカーネルドライバ・Device Tree・必須 Linux 6.12 パッチ・カーネル設定フラグメントを供給します：

- **[`nerves_system_f3rp70`](https://github.com/tombo-works/nerves_system_f3rp70)**: Nerves 2 / Elixir システム（常駐 12 ドライバ組込 `=y`・A/B OTA・Y2038 対応）。
- **[`f3rp70-debian`](https://github.com/tombo-works/f3rp70-debian)**: Debian 13（`trixie` / `armhf`・`t64`）評価・リファレンス SD イメージビルダー（in-tree モジュール `=m`・OverlayFS RO 保護）。

## 対応ベースカーネル

- **基準 CIP カーネル**: `linux-cip` `v6.12.111-cip32`（commit `f721d8d6df5972522a35438cf356d6a41836aff1`）
- **PREEMPT_RT（任意）**:
  - RT ON 時は [patches/6.12/rt-6.12.111-rt21.sha256](patches/6.12/rt-6.12.111-rt21.sha256) に記載の公式 RT パッチ（`patch-6.12.111-rt21.patch.xz`）を取得・SHA-256 検証して適用し、`configs/f3rp70-rt.fragment` を重ねます（RT パッチ本体は同梱しません）。
  - RT OFF 時は外部 RT パッチを適用せず、`configs/f3rp70-base.fragment` のみを使用します。

## ディレクトリ構成

| パス | 内容 |
| --- | --- |
| `configs/f3rp70-base.fragment` | F3RP70 基板必須カーネル設定フラグメント（OS/RT 非依存） |
| `configs/f3rp70-rt.fragment` | `PREEMPT_RT` 有効化差分フラグメント（任意） |
| `dts/xilinx/zynq-f3rp70.dts` | F3RP70-2L ボード Device Tree（`mmc0`/`mmc1` alias 含む） |
| `dts/bindings/` | YAML Device Tree bindings 5 ファイル（`GPL-2.0-only OR BSD-2-Clause`） |
| `patches/6.12/` | 必須カーネルパッチ 2 本（KSZ9031 8 ms FLP、F3RP70 SysV IPC 送信ヘルパ）＋任意 RT パッチ SHA-256 |
| `drivers/f3rp70/` | 全 13 カーネルドライバ（常駐 12＋任意診断 1）および in-tree `Kconfig` / `Makefile`（`=y` / `=m` 両対応） |
| `tools/f3rp70-phy-dump/` | 独立診断 CLI `f3rp70-phy-dump`（C ソース・`Makefile`・bash/zsh 補完） |
| `userspace/udev/99-f3rp70.rules` | `/dev/m3*`（`0666`）・`/dev/rtc` 向け udev ルール例 |
| `userspace/modules-load.d/f3rp70.conf` | モジュール（`=m`）運用時の 3 段ロード順設定例 |
| `userspace/modprobe.d/f3rp70.conf` | モジュールオプション設定例（`options f3rp70-rtc allow_set_time=1`） |
| `boot/uEnv.txt.example` | 工場出荷 QSPI U-Boot 向け `uEnv.txt`・推奨 `bootargs` 参考例 |
| `scripts/apply-to-kernel.sh` | Linux 6.12 カーネルソースツリーへのべき等適用スクリプト |
| `docs/` | [アーキテクチャ](docs/architecture.ja.md) / [libm3 互換契約](docs/libm3-compatibility.ja.md) / [Y2038 ガイド](docs/y2038.ja.md) / [開発者ガイド](docs/for-developers.ja.md) |
| `VERSION` / `SYNCED_FROM` | セマンティックバージョンおよび決定論的エクスポート SHA-256 マニフェスト |

## クイックスタート

```bash
# f3rp70-linux-bsp リポジトリルート直下で実行
# 1. （任意・RT ON 時のみ）公式 PREEMPT_RT パッチを取得・検証・適用
#    curl -LO https://cdn.kernel.org/pub/linux/kernel/projects/rt/6.12/older/patch-6.12.111-rt21.patch.xz
#    sha256sum -c patches/6.12/rt-6.12.111-rt21.sha256
#    xzcat patch-6.12.111-rt21.patch.xz | patch -d <KERNEL_SRC_DIR> -p1 --fuzz=0

# 2. 必須 2 パッチ・ボード DTS・in-tree drivers/f3rp70 をべき等適用
./scripts/apply-to-kernel.sh <KERNEL_SRC_DIR>

# 3. Zynq 単体ベース .config を生成し F3RP70 フラグメントをマージ
cd <KERNEL_SRC_DIR>
printf 'CONFIG_ARCH_ZYNQ=y\n' > .config
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- olddefconfig
ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- scripts/kconfig/merge_config.sh -m .config \
    /path/to/f3rp70-linux-bsp/configs/f3rp70-base.fragment
# PREEMPT_RT ビルド時はさらに configs/f3rp70-rt.fragment を追加
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- olddefconfig
```

### 上位 OS 別の `CONFIG_F3RP70_*` 選択方針

- **カーネル組込（`=y`、例: `nerves_system_f3rp70`）**:
  - 常駐 12 ドライバをすべて `=y` に設定します。Level 1（`device_initcall`）→ Level 2（`device_initcall`＋`EPROBE_DEFER` / `m3dev`: `late_initcall`）→ Level 3（`late_initcall_sync`）の 3 段順で自動初期化されます。
  - `/dev/rtc0` への時刻書込みを許可するため、カーネル `bootargs` へ `f3rp70_rtc.allow_set_time=1` を付与してください。
- **in-tree モジュール（`=m`、例: `f3rp70-debian`）**:
  - 常駐 12 ドライバをすべて `=m` に設定します。`drivers/f3rp70/` として in-tree ビルドされるため、全 `.ko` は `intree: Y` となりカーネル taint は立ちません（`/proc/sys/kernel/tainted = 0`）。
  - `userspace/udev/99-f3rp70.rules`、`userspace/modules-load.d/f3rp70.conf`、`userspace/modprobe.d/f3rp70.conf` を配置してください。
- **独立診断ドライバ（`CONFIG_F3RP70_PHY_DUMP`）**:
  - 既定は `n` です。Ethernet PHY 診断が必要な場合のみ `=m` または `=y` を有効化し、`make -C tools/f3rp70-phy-dump CC=arm-linux-gnueabihf-gcc` で CLI をクロスビルドします（既定で 64-bit `time_t` フラグ `-D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64` が有効です。詳細なクロスビルド例は [docs/for-developers.ja.md](docs/for-developers.ja.md) を参照してください）。`=m` 時は自動ロードされないため `sudo modprobe f3rp70-phy-dump` で手動ロードして使用します（`/dev/f3rp70-phy-dump` は root 読取専用 `0400`）。

単体クロスビルド検証、他 OS への移植チェックリスト（`multi_v7_defconfig` 不可理由・`vmalloc=512M`・`CONFIG_PM=n`）、コントリビューション方針の詳細は [docs/for-developers.ja.md](docs/for-developers.ja.md) を参照してください。

## ドキュメント

- [docs/architecture.ja.md](docs/architecture.ja.md) — 3 段単方向ドライバ階層・Kconfig 依存関係・必須カーネルパッチ
- [docs/libm3-compatibility.ja.md](docs/libm3-compatibility.ja.md) — `/dev/m3*` デバイスノード・ABI 互換仕様・`libm3.so` 境界
- [docs/y2038.ja.md](docs/y2038.ja.md) — 64-bit `time_t`（`time64`）およびバッテリバックアップ RTC（1970〜2069 年 UTC）ガイド
- [docs/for-developers.ja.md](docs/for-developers.ja.md) — 単体 4 象限クロスビルド・上位 OS 移植チェックリスト・運用フロー

## 制限事項

- **検証済み機種**: 実機検証済みは **F3RP70-2L**（`zynq-f3rp70.dtb`）のみです。`F3RP70-1R` 等その他バリアントは未検証です。
- **Zynq 単体ベース設定必須**: `multi_v7_defconfig` は他社 SoC が `CONFIG_PM=y` を強制選択するため使用しないでください（`CONFIG_PM`・`CONFIG_CPU_IDLE`・`CONFIG_CPUFREQ_DT` の無効維持が必須です）。
- **非 RT 検証範囲**: 非 RT（`RT OFF`）構成は独立クロスビルド（`=y` / `=m`、`W=1 -Werror` 警告 0）で確認済みですが、実機起動検証は `PREEMPT_RT` ON 版で実施しています。
- **工場出荷 QSPI NOR 保護と MTD マップ**: **工場出荷 QSPI NOR フラッシュを絶対に消去・書込みしないでください**。非公開の工場出荷 `BOOT.BIN`（FSBL・FPGA ビットストリーム・工場 U-Boot）および個体 MAC/機種名領域が格納されており、破損すると本体が起動不能になります。`zynq-f3rp70.dts` では末尾 64 KiB のみを `/dev/mtd2`（`reserved`・読取専用）として露出し、`CONFIG_MTD_SPI_NOR_SWP_KEEP=y` と `CONFIG_MTD_PARTITIONED_MASTER=n` により先頭 `BOOT.BIN` 領域を非露出に保っています（`/dev/mtd0`＝256 MiB 並列 NOR `user`、`/dev/mtd1`＝7.5 MiB バッテリバックアップ ユーザー SRAM `user sram`）。
- **SD カード**: 工場出荷 QSPI U-Boot は一切改変しません。長期安定運用のため、microSD 変換アダプタを避けフルサイズ SD カードの使用を推奨します。
- **側面 PCI コネクタ（[F3UM13-2N](https://www.yokogawa.co.jp/solutions/products-and-services/control/control-devices/real-time-os-controller/rtos-utility/rtos-multichannel-rs/) 多チャネル RS 通信モジュール向け PCI ホスト）**: 対応意思はありますが、検証用モジュールを入手できていないため現時点では未対応です。対応開発に向けたモジュールの貸与等にご協力いただける場合は、[GitHub Issues](https://github.com/tombo-works/f3rp70-linux-bsp/issues) 等よりご連絡いただけると大変ありがたいです。
- **内部バス専用**: F3RP70-2L にはユーザー向け外部 GPIO / I2C / SPI ピンヘッダはありません（外部 I/O には `/dev/m3io` 経由の FA-M3 モジュールを使用してください。`/dev/i2c-1` への意図しない書込みを避けてください。`SPI0` / `spi1.0` は既定で未バインドです）。

## プロプライエタリバイナリ非同梱

本 BSP は **オープンソースのカーネルドライバ・Device Tree・パッチ・補助スクリプトのみ** を含みます。横河電機のプロプライエタリなユーザー空間ライブラリ・ヘッダ・デーモン・ユーティリティ（`libm3.so`、`libert3dgc.so`、`ert3dgsd` 等）は **一切含みません**。ユーザー空間互換は既存の公開 `/dev/m3*` ioctl ABI に基づきます。詳細は [docs/libm3-compatibility.ja.md](docs/libm3-compatibility.ja.md) を参照してください。

## ライセンス

- リポジトリ既定ライセンス: `GPL-2.0-only`（[LICENSE](LICENSE)、[LICENSES/GPL-2.0-only.txt](LICENSES/GPL-2.0-only.txt)）
- `drivers/f3rp70/f3rp70-rtc/`: `GPL-2.0-or-later`（[LICENSES/GPL-2.0-or-later.txt](LICENSES/GPL-2.0-or-later.txt)）
- `dts/bindings/**/*.yaml`: `GPL-2.0-only OR BSD-2-Clause`（[LICENSES/BSD-2-Clause.txt](LICENSES/BSD-2-Clause.txt)）

全ファイルの著作権・ライセンス対応は [REUSE.toml](REUSE.toml) および各ファイルの SPDX ヘッダを参照してください。

## 免責事項・商標

- 本プロジェクトは Tombo Works による独立した非公式オープンソースプロジェクトであり、横河電機株式会社（Yokogawa Electric Corporation）による公式製品、公式サポート、提携、または承認を受けたものではありません。本プロジェクトに関する問い合わせを横河電機株式会社へ行わないでください。
- 本ソフトウェアおよびドキュメントは「現状のまま（AS IS）」で提供され、明示または黙示を問わずいかなる保証も行いません。実機・実設備への適用は利用者自身の責任において十分な検証のうえで行ってください。
- 「Yokogawa」「FA-M3」「e-RT3」は横河電機株式会社の商標または登録商標です。「Linux」は Linus Torvalds 氏の登録商標、「Debian」は Software in the Public Interest, Inc. の登録商標です。その他記載されている会社名・製品名は各社の商標または登録商標です。
