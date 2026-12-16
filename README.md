# f3rp70-linux-bsp

横河電機製 F3RP70（Xilinx Zynq-7000 / Dual Cortex-A9 ARMv7-A）向けの **CIP Linux 6.12 公開 BSP**（Board Support Package）です。

Nerves 2（組込 `=y` 標準）および Debian 13 `trixie` `armhf`（in-tree モジュール `=m` 標準）など、複数の上位 OS へ共通のカーネルドライバ・Device Tree・必須パッチ・設定フラグメントを供給する配布専用リポジトリです。

## ライセンスと権利境界

- 本 BSP は **GPLv2 の Linux カーネルドライバ・DTS・DT bindings・パッチおよび付属の補助スクリプトのみ** を含みます。
- **横河電機のプロプライエタリライブラリ（`libm3.so` 等）やバイナリは一切含みません。** ユーザー空間互換は既存の公開 ABI（`/dev/m3*` ioctl）に基づきます。
- ライセンス詳細:
  - 既定ライセンス: `GPL-2.0-only`（[LICENSE](LICENSE)、[LICENSES/GPL-2.0-only.txt](LICENSES/GPL-2.0-only.txt)）
  - `drivers/f3rp70/f3rp70-rtc/`: `GPL-2.0-or-later`（[LICENSES/GPL-2.0-or-later.txt](LICENSES/GPL-2.0-or-later.txt)）
  - `dts/bindings/**/*.yaml`: `GPL-2.0-only OR BSD-2-Clause`（[LICENSES/BSD-2-Clause.txt](LICENSES/BSD-2-Clause.txt)）

## 対応ベースカーネル

- **基準 CIP カーネル**: `linux-cip` `v6.12.111-cip32`（commit `f721d8d6df5972522a35438cf356d6a41836aff1`）
- **PREEMPT_RT（任意）**:
  - RT ON 時は [patches/6.12/rt-6.12.111-rt21.sha256](patches/6.12/rt-6.12.111-rt21.sha256) に記載の公式 RT パッチを取得・SHA-256 検証して適用し、`configs/f3rp70-rt.fragment` を重ねます（RT パッチ本体は同梱しません）。
  - RT OFF 時は外部 RT パッチを適用せず、`configs/f3rp70-base.fragment` のみを使用します。

## ディレクトリ構成

| パス | 内容 |
| --- | --- |
| `configs/f3rp70-base.fragment` | F3RP70 基板必須カーネル設定（OS/RT 非依存） |
| `configs/f3rp70-rt.fragment` | PREEMPT_RT 有効化差分（RT ON 時のみ重ねる） |
| `dts/xilinx/zynq-f3rp70.dts` | F3RP70 ボード Device Tree |
| `dts/bindings/` | YAML Device Tree bindings（5 ファイル） |
| `patches/6.12/` | 必須カーネルパッチ 2 本（KSZ9031 8ms FLP、F3RP70 SysV IPC 送信ヘルパ）＋任意 RT パッチ SHA-256 定義 |
| `drivers/f3rp70/` | 全 13 カーネルドライバ（常駐 12＋任意診断 1）および in-tree `Kconfig` / `Makefile`（`=y` / `=m` 両対応） |
| `tools/f3rp70-phy-dump/` | 独立診断 CLI `f3rp70-phy-dump`（`Makefile`・C ソース・bash/zsh 補完） |
| `userspace/udev/99-f3rp70.rules` | `/dev/m3*`・`/dev/rtc` 向け udev ルール例 |
| `userspace/modules-load.d/f3rp70.conf` | モジュール（`=m`）運用時の 3 段ロード順設定例 |
| `userspace/modprobe.d/f3rp70.conf` | モジュール（`=m`）運用時の `f3rp70-rtc` 書込み許可設定例 |
| `boot/uEnv.txt.example` | 工場出荷 QSPI U-Boot 向け `uEnv.txt`・推奨 `bootargs` 参考例（本番 `uEnv.txt` は上位 OS 側で管理） |
| `scripts/apply-to-kernel.sh` | Linux 6.12 カーネルツリーへのべき等適用スクリプト |
| `docs/` | [アーキテクチャ](docs/architecture.md) / [libm3 互換契約](docs/libm3-compatibility.md) / [Y2038 ガイド](docs/y2038.md) |
| `VERSION` / `SYNCED_FROM` | セマンティックバージョンおよびエクスポート元マニフェスト（SHA-256） |

## Linux 6.12 カーネルツリーへの適用手順

```bash
# 1. （任意・RT ON 時のみ）公式 RT パッチを適用
#    sha256sum -c patches/6.12/rt-6.12.111-rt21.sha256
#    xzcat patch-6.12.111-rt21.patch.xz | patch -d <KERNEL_SRC_DIR> -p1

# 2. F3RP70 BSP（必須 2 パッチ・DTS・drivers/f3rp70）をべき等適用
./scripts/apply-to-kernel.sh <KERNEL_SRC_DIR>

# 3. ベース設定へ F3RP70 フラグメントをマージ
#    RT OFF 例:
cd <KERNEL_SRC_DIR>
ARCH=arm scripts/kconfig/merge_config.sh -m .config \
    /path/to/f3rp70-linux-bsp/configs/f3rp70-base.fragment
#    RT ON の場合はさらに f3rp70-rt.fragment を追加
```

### 上位 OS 別の `CONFIG_F3RP70_*` 選択方針

- **Nerves 2（組込 `=y` 標準）**:
  - 常駐 12 ドライバを `CONFIG_F3RP70_*=y` に設定して `zImage` へ組み込みます。
  - `=y` 時は Level 1（`device_initcall`）→ Level 2（`device_initcall`＋`EPROBE_DEFER` / `m3dev`: `late_initcall`）→ Level 3（`late_initcall_sync`）の 3 段順で自動初期化されます。
  - RTC への時刻書込みを許可するため、カーネル `bootargs` へ `f3rp70_rtc.allow_set_time=1` を付与してください。
- **Debian 13 `trixie` `armhf`（in-tree `=m` 標準）**:
  - 常駐 12 ドライバを `CONFIG_F3RP70_*=m` に設定します。in-tree ビルドのため `.ko` は `intree: Y` / taint 0 となります。
  - `userspace/udev/99-f3rp70.rules`、`userspace/modules-load.d/f3rp70.conf`、および `userspace/modprobe.d/f3rp70.conf` を配置してください。
- **推奨 `bootargs` と U-Boot 注意点（詳細例: [boot/uEnv.txt.example](boot/uEnv.txt.example)）**:
  - ベース設定は Zynq 単体 defconfig を使用してください（`multi_v7_defconfig` は他社 SoC が `CONFIG_PM=y` を強制選択します）。
  - 推奨 `bootargs`: `console=ttyPS0,115200 vmalloc=512M`（256 MiB 並列 NOR Flash 必須）、`=y` 時は＋`f3rp70_rtc.allow_set_time=1`（`CONFIG_LOG_BUF_SHIFT=17`［128 KiB］により `printk` 起動ログのドロップを防止）。
  - 実証済み RAM 配置: `zImage` `0x04000000` / `zynq-f3rp70.dtb` `0x08000000` / initramfs `0x09000000`。
- **独立診断ドライバ（`CONFIG_F3RP70_PHY_DUMP`）**:
  - 既定は `n` です。Ethernet PHY 診断が必要な場合のみ `=m` または `=y` を有効化し、`tools/f3rp70-phy-dump/` で CLI をクロスビルドします。

```bash
make -C tools/f3rp70-phy-dump CC=arm-linux-gnueabihf-gcc
```
