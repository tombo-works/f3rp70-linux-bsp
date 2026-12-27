# 開発者・OS 移植ガイド（`f3rp70-linux-bsp`）

[English](for-developers.md) | 日本語

本書では、`f3rp70-linux-bsp` の単体クロスビルド検証手順、カスタム Linux ディストリビューション（Yocto / Buildroot 等）への組み込みチェックリスト、および Issue / PR 運用方針を説明します。

## 単体クロスビルド検証手順

Ubuntu 24.04（`x86_64`）ホストに必須パッケージを導入します：

```bash
sudo apt install -y \
  bc bison build-essential curl flex gcc-arm-linux-gnueabihf \
  git libc6-dev-armhf-cross libelf-dev libssl-dev make patch xz-utils
```

`f3rp70-linux-bsp` リポジトリルート直下で以下を実行し、素の `linux-cip` `v6.12.111-cip32` ツリーに対して全 13 ドライバ（`=y` / `=m`、RT ON / OFF）を単体クロスビルド検証できます：

```bash
# 1. linux-cip v6.12.111-cip32 (commit f721d8d6df5972522a35438cf356d6a41836aff1) を取得
git clone --branch v6.12.111-cip32 --depth 1 \
    https://git.kernel.org/pub/scm/linux/kernel/git/cip/linux-cip.git linux-src

# 2. （RT ON 時。非 RT ビルド時は本手順と下記 ../configs/f3rp70-rt.fragment を省略）patch-6.12.111-rt21.patch.xz を取得・検証して適用
curl -LO https://cdn.kernel.org/pub/linux/kernel/projects/rt/6.12/older/patch-6.12.111-rt21.patch.xz
sha256sum -c patches/6.12/rt-6.12.111-rt21.sha256
xzcat patch-6.12.111-rt21.patch.xz | patch -d linux-src -p1 --fuzz=0

# 3. F3RP70 BSP の必須パッチ・ボード DTS・in-tree drivers/f3rp70 を適用
./scripts/apply-to-kernel.sh linux-src

# 4. Zynq 単体ベース .config を生成し BSP フラグメントをマージ（非 RT ビルド時は ../configs/f3rp70-rt.fragment を省略）、
#    全 13 F3RP70 ドライバを有効化（=m、組込時は --disable MODULES と --enable）した上で olddefconfig を実行
mkdir -p kout
printf 'CONFIG_ARCH_ZYNQ=y\n' > kout/.config
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout olddefconfig
(
  cd linux-src
  ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- ./scripts/kconfig/merge_config.sh -m -O ../kout \
      ../kout/.config ../configs/f3rp70-base.fragment ../configs/f3rp70-rt.fragment
  ./scripts/config --file ../kout/.config --enable MODULES --enable F3RP70_DRIVERS
  for sym in F3RP70_SYSHW F3RP70_SRAM F3RP70_RTC F3RP70_BUS \
             F3RP70_M3SYSCTL F3RP70_M3IO F3RP70_M3CPU F3RP70_M3RAS \
             F3RP70_M3DEV F3RP70_M3WDT F3RP70_M3MCOM F3RP70_M3FLNET \
             F3RP70_PHY_DUMP; do
    ./scripts/config --file ../kout/.config --module "$sym"
  done
)
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout olddefconfig

# 5. zImage・DTB をビルドし、drivers/f3rp70/ の厳格な W=1 -Werror を検証
#    （=y 組込［--disable MODULES］時は `modules` ターゲットを省略）
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout -j"$(nproc)" \
    zImage xilinx/zynq-f3rp70.dtb modules
make -C linux-src ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=../kout -j"$(nproc)" \
    W=1 KCFLAGS=-Werror drivers/f3rp70/
```

### 診断 CLI `f3rp70-phy-dump` のクロスビルド

```bash
make -C tools/f3rp70-phy-dump \
    CC=arm-linux-gnueabihf-gcc \
    UAPI_DIR="$PWD/drivers/f3rp70/f3rp70-phy-dump" \
    CFLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64"
```

生成バイナリは `readelf -A` および `readelf --dyn-syms -W` で NEON と 64-bit `time_t` シンボルを確認してください。

## カスタム上位 OS への移植チェックリスト

Yocto・Buildroot・その他の Linux ビルダーへ `f3rp70-linux-bsp` を統合する際の必須確認事項です：

- **Zynq 単体ベース `.config` を使う**: 他社 ARMv7 SoC が `CONFIG_PM=y` を強制選択するため `multi_v7_defconfig` は使用しないでください。`olddefconfig` 後も `# CONFIG_PM is not set`・`# CONFIG_CPU_IDLE is not set`・`# CONFIG_CPUFREQ_DT is not set` が維持されていることを確認します。
- **工場 QSPI NOR 保護（`CONFIG_MTD_SPI_NOR_SWP_KEEP=y`・`CONFIG_MTD_PARTITIONED_MASTER=n`）**: `spi-nor` が probe 時にチップのソフトウェア書込保護ビットを自動解除するのを抑止し、16 MiB QSPI 全体のマスター MTD 非露出を維持します（Linux からは末尾 64 KiB の `/dev/mtd2` `reserved` 読取専用のみ露出、`/dev/mtd0`＝256 MiB 並列 NOR、`/dev/mtd1`＝7.5 MiB ユーザー SRAM）。
- **`CONFIG_SYSVIPC=y` ＆ `# CONFIG_RTC_INTF_DEV_UIE_EMUL is not set` を維持**: `CONFIG_SYSVIPC=y` は F3RP70 IPC 通知パッチ（`f3rp70_do_msgsnd()`）および `m3io`/`m3cpu`/`m3ras` に必須、`RTC_INTF_DEV_UIE_EMUL` は `f3rp70-rtc` の前提条件として無効維持が必要です。
- **`bootargs` に `vmalloc=512M` を維持**: 1 GiB DDR3 SDRAM 上でオンボード 256 MiB 並列 NOR Flash を安全にマップするために必須です。
- **`CONFIG_LOG_BUF_SHIFT=17`（128 KiB）を維持**: シリアルコンソール（`ttyPS0,115200`）での起動時 `printk messages dropped` を防ぎます。
- **SD スロット番号の決定論的一致**: `dts/xilinx/zynq-f3rp70.dts` は `mmc0 = &sdhci1`（前面 SD1 → `/dev/mmcblk0`）・`mmc1 = &sdhci0`（内部 SD2 → `/dev/mmcblk1`）を定義しており、工場出荷 QSPI U-Boot と一致します。
- **独立した 2 系統の Watchdog**: Zynq PS Cadence WDT（`/dev/watchdog0`）と FA-M3 BIC WDT（`/dev/m3wdt`、probe 時無効）は独立しています。`CONFIG_WATCHDOG_NOWAYOUT` は上位 OS の運用方針に合わせて選択してください（Nerves `nerves_heart` は `=y`、一般的な Debian 保守用途は `=n`）。
- **RTC 書込み許可と Y2038 起動時同期**: `=y` 時は `f3rp70_rtc.allow_set_time=1`、`=m` 時は `userspace/modprobe.d/f3rp70.conf` を設定し、起動初期に 64-bit `hwclock --hctosys --utc` を実行してください（[docs/y2038.ja.md](y2038.ja.md)）。

## 同期運用モデルとコントリビューション

- **決定論的同期（`SYNCED_FROM`）**: 本公開 BSP リポジトリは上流の F3RP70 ドライバ開発・実機検証ツリーから決定論的にエクスポートされており、`SYNCED_FROM` にエクスポート元コミット・基準 CIP カーネルコミット・全ファイルの SHA-256 を記録しています。
- **品質基準**: 全カーネル C/H ファイルは Linux `checkpatch.pl --strict`、3 段単方向ドメイン階層（[docs/architecture.ja.md](architecture.ja.md)）、`W=1 KCFLAGS=-Werror`、`shellcheck`、および REUSE 3.3 SPDX 準拠を満たしています。
- **Issue・PR**: バグ報告や他バリアント機での動作報告・PR は [GitHub](https://github.com/tombo-works/f3rp70-linux-bsp) で歓迎します。採択された変更は `SYNCED_FROM` の整合を保つため、上流開発ツリーで統合・実機検証したうえで本リポジトリへ再同期されます。
