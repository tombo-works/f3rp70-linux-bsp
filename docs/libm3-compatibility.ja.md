# `libm3` 互換契約（公開 ABI 概要）

[English](libm3-compatibility.md) | 日本語

`f3rp70-linux-bsp` の常駐 12 カーネルドライバは、横河電機 F3RP70 向けユーザー空間ライブラリ（`libm3.so.1`、全 8 デバイス・全 127 公開 C API）および標準ユーティリティの直接 `ioctl` に対する `/dev/m3*` キャラクターデバイス・ABI 互換を維持しており、横河公式 Linux 4.14 の FA-M3 バックプレーン向けカーネル機能と同等水準の機能を実装しています（側面 PCI コネクタの `F3UM` ユーティリティモジュール向け PCI ホストのみ検証機材未入手のため未対応）。

> **注意**: 横河電機のプロプライエタリなユーザー空間ライブラリ・ヘッダ・デーモン（`libm3.so.1.0.2`、`libert3dgc.so`、`ert3dgsd` 等）は本 BSP に **一切含まれません**。正規の F3RP70 環境を所有するユーザー自身が別途配置して利用する前提です。

## デバイスノードと権限

| デバイスノード | 担当ドライバ | 推奨権限 | 主な機能 |
| --- | --- | --- | --- |
| `/dev/m3sysctl` | `f3rp70-m3sysctl` | `0666` | 前面 LED・ロータリ/モードスイッチ・バッテリ/SD 状態・SRAM ログ書込み（`/proc/m3log`） |
| `/dev/m3io` | `f3rp70-m3io` | `0666` | FA-M3 I/O モジュール読書き・割込み通知・レジスタ・DMA バースト・SRAM バックアップ/復元 |
| `/dev/m3cpu` | `f3rp70-m3cpu` | `0666` | CPU 構成取得・他 CPU 双方向シグナル・共有通信領域・M コマンドクライアント |
| `/dev/m3dev` | `f3rp70-m3dev` | `0666` | 内部 RAM/SRAM デバイス・共有/共通デバイス・リンクデバイス（`L`/`W`） |
| `/dev/m3ras` | `f3rp70-m3ras` | `0666` | 電源断/電池低下/過熱イベント・LR/CPU チェック・ハードリセット・FAIL 接点出力 |
| `/dev/m3wdt` | `f3rp70-m3wdt` | `0666` | FA-M3 BIC ウォッチドッグ（`RESET` / `HALT` / `SIG` モード・`CLOSESTOP`・probe 時無効） |
| `/dev/m3mcom` | `f3rp70-m3mcom` | `0666` | CPU 間 M コマンド受信サーバ（`/proc/m3mcom`） |
| `/dev/m3flnet` | `f3rp70-m3flnet` | `0666` | FL-net（`F3LX02-2N`）サイクリックリフレッシュ・メッセージ通信（`/proc/m3flnet`） |

`udev` 環境では [userspace/udev/99-f3rp70.rules](../userspace/udev/99-f3rp70.rules) を適用することで `0666` 権限を自動設定できます。

## ABI 互換上の主要仕様

- **ARM32 little-endian ABI**: 全 `/dev/m3*` `ioctl` は ARM32 little-endian（`long` = 4 バイト）の既存命令値・ペイロード構造体レイアウト・コピー長を維持します。
- **サブシステム独自 errno の維持**: 既存ユーザー空間分岐および診断ログ互換のため、サブシステム別の独自負値 errno（157〜460 帯）を汎用 errno へ丸めず維持します。
- **SysV IPC 経由の割込み通知**: `m3io` / `m3cpu` / `m3ras` の割込み通知は、ユーザー空間が指定した SysV メッセージキュー ID へカーネル内ヘルパ `f3rp70_do_msgsnd()` 経由で送信されます（`CONFIG_SYSVIPC=y` 必須）。
- **8 MiB SRAM 領域分割**: `f3rp70-sram` が 8 MiB バッテリバックアップ SRAM を一元所有し、ユーザ MTD（7.5 MiB）・システム領域・永続ログリング（256 KiB、`/proc/m3log`）を排他管理します。
- **光増設サブユニット対応（`F3LR01-0N`）**: 起動時接続および増設側電源後入れ時のホットアド動的スロット登録（ユニット 1〜7）・他 CPU への `COD_SUBU` 通知・`m3mcom` テーブル自動再構築・SRAM ログ記録・`M3RAS_LR_CHK` 断線/異常診断に対応しています。
- **Y2038 / 64-bit `time_t` 互換性**: 静的 ABI 監査により、`libm3.so.1.0.2` は `time_t` / `timespec` / `timeval` / `stat` 依存シンボルを一切持たないことが確認されており、2038 年以降も 64-bit `time_t` アプリから無改変でリンク・実行できます。詳細は [docs/y2038.ja.md](y2038.ja.md) を参照してください。

## カーネルおよび初期化順序の要件

- **カーネル組込（`=y`）構成**: 常駐 12 ドライバはユーザー空間起動前に 3 段順で自動初期化され、`devtmpfs`（`CONFIG_DEVTMPFS_MOUNT=y`）経由で `/dev/m3*` が利用可能になります。
- **モジュール（`=m`）構成**: [userspace/modules-load.d/f3rp70.conf](../userspace/modules-load.d/f3rp70.conf) で 3 段順にロードし、[userspace/udev/99-f3rp70.rules](../userspace/udev/99-f3rp70.rules) を配備してください。`libm3.so.1` はプロセス起動時の共有ライブラリコンストラクタで `/dev/m3*`（`/dev/m3wdt` を除く）を `open()` するため、`libm3.so.1` にリンクしたアプリを起動する前にモジュールロードと udev 反映を完了させてください。
