# libm3 互換契約（公開 ABI 概要）

本 BSP の常駐 12 ドライバは、F3RP70 Linux 向けユーザー空間ライブラリ（`libm3.so.1`）が利用する `/dev/m3*` キャラクターデバイスおよび `ioctl` ABI との互換性を維持するよう設計されています。

> **注意**: 本 BSP には横河電機製プロプライエタリライブラリ（`libm3.so.1` 等）およびバイナリは含まれません。F3RP70 を所有するユーザー自身が正規環境から必要なライブラリを配置して利用する前提です。

## デバイスノードと権限

| デバイスノード | 担当ドライバ | 推奨権限 | 主な機能 |
| --- | --- | --- | --- |
| `/dev/m3sysctl` | `f3rp70-m3sysctl` | `0666` | LED・スイッチ・バッテリ・SD 状態・SRAM ログ書込み（`/proc/m3log` 参照） |
| `/dev/m3io` | `f3rp70-m3io` | `0666` | I/O モジュール読書き・割込み通知・レジスタアクセス・DMA バースト・SRAM バックアップ/復元 |
| `/dev/m3cpu` | `f3rp70-m3cpu` | `0666` | CPU 構成取得・他 CPU 双方向シグナル・共有通信領域・M コマンドクライアント |
| `/dev/m3dev` | `f3rp70-m3dev` | `0666` | 内部 RAM/SRAM デバイス・共有/共通デバイス・リンクデバイス（L/W） |
| `/dev/m3ras` | `f3rp70-m3ras` | `0666` | 電源断/電池低下/過熱通知・LR/CPU チェック・ハードリセット・FAIL 接点出力 |
| `/dev/m3wdt` | `f3rp70-m3wdt` | `0666` | ウォッチドッグ（`RESET` / `HALT` / `SIG` モード・`CLOSESTOP`） |
| `/dev/m3mcom` | `f3rp70-m3mcom` | `0666` | CPU 間 M コマンド受信サーバ（`/proc/m3mcom` 状態確認） |
| `/dev/m3flnet` | `f3rp70-m3flnet` | `0666` | FL-net（F3LX02-2N）サイクリックリフレッシュ・メッセージ通信（`/proc/m3flnet` 状態確認） |

`udev` 環境では [userspace/udev/99-f3rp70.rules](../userspace/udev/99-f3rp70.rules) を適用することで権限を自動設定できます。

## ABI 互換上の主要仕様

- **ARM32 little-endian ABI**: 全 `/dev/m3*` `ioctl` は ARM32 little-endian（`long` = 4 バイト）の既存ペイロードレイアウト・命令値・コピー長を維持します。
- **独自 errno 値の維持**: 既存ユーザー空間分岐およびログ出力互換のため、サブシステム別の独自負値 errno（157〜460 帯）を標準 errno へ丸めず維持します。
- **割込み通知と SysV IPC**: `m3io` / `m3cpu` / `m3ras` の割込み通知は、ユーザー空間が指定した SysV メッセージキュー ID へカーネル内ヘルパ `f3rp70_do_msgsnd()` 経由で送信されます（`CONFIG_SYSVIPC=y` 必須）。
- **SRAM 領域分割**: 8 MiB バッテリバックアップ SRAM を `f3rp70-sram` が一元所有し、ユーザ MTD（7.5 MiB）・システム領域・永続ログリング（256 KiB、`/proc/m3log`）へ排他管理します。
- **起動順序**: `libm3.so.1` はライブラリロード時のコンストラクタで各 `/dev/m3*`（`m3wdt` を除く）を `open()` するため、アプリケーション起動前に常駐 12 ドライバの初期化を完了させてください。
