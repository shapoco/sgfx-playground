# 福岡市ウェザーステーション for M5Stack CoreP4X（v2）

> **v2（2026-12-19）**: 初版（v1）は ESP-IDF 5.5.1 でビルドしたため
> ESP32-P4 リビジョン v1.99 まで対応のイメージになり、CoreP4X の
> 実チップ（v3.2）では起動しませんでした（画面真っ暗・USB シリアル
> 消滅）。v2 は ESP-IDF v5.5.7 + `CONFIG_ESP32P4_REV_MIN_300=y`
> （対応 v3.0〜v3.99）で再ビルドし、パーティションテーブルを
> 0x9000 へ移動、C6 未装着時の ESP-Hosted 自動再起動を無効化、
> Wi-Fi 初期化を遅延・非致命化しています。v1 のバイナリは使わないで
> ください。

M5Stack CoreP4X（ESP32-P4 / 480×480 MIPI-DSI タッチパネル / 16MB Flash /
32MB PSRAM）で動く、[ShapoGFX](https://github.com/shapoco/shapo-gfx) 製の
ウェザーステーションです。

- **背景**: Windows XP の壁紙「草原」のような風景をリアルタイム 3D で描画。
  視点は草丈ほどの高さ。遠景は陰影付きポリゴン地形の緑の丘、近景は草葉を
  1 本ずつポリゴン（1 本 2 三角形、最大 3,400 本）で描き、風で揺らします。
  空・雲・太陽/月・星・霧・雨/雪・雷（稲光）は現在の天気と時刻に連動して
  変化し、アニメーションします。
- **前面**: 福岡市の現況（気温・天気アイコン・体感・湿度・風・降水）と、
  2 時間ごとの予報 6 件・日予報 5 件を、黒く縁取られた白字（日本語フォント
  同梱）とベクターアイコンで表示します。
- **天気データ**: [Open-Meteo](https://open-meteo.com/)（API キー不要、
  福岡市・JST）。15 分ごとに再取得。時刻は SNTP 同期（JST）。

## 重要な注意: CoreP4X 本体に Wi-Fi はありません

ESP32-P4 には無線がなく、CoreP4X 本体は**有線 Ethernet（IP101GRI）内蔵**、
Wi-Fi は別売りの **Stamp-AddOn C6 For P4 モジュール**（ESP32-C6、SDIO 接続、
ESP-Hosted 経由）が必要です。本ファームウェアは両対応です。

1. **有線 LAN**: ケーブルを挿すだけ。DHCP で取得し、設定は一切不要です。
2. **Wi-Fi（C6 モジュール装着時）**: 初回は本体が設定用アクセスポイント
   `FukuokaWeather-Setup`（オープン）を立てます。スマホで接続すると
   キャプティブポータルが開くので、自宅の 2.4GHz Wi-Fi の SSID と
   パスワードを入力してください。設定は NVS に保存され、次回から自動接続
   します。有線/Wi-Fi 接続後は、本体画面右上に表示される IP アドレスへ
   ブラウザでアクセスしても同じ設定ページが開きます（設定変更用）。
   シリアルコンソールから `wifi <SSID> <パスワード>` でも設定できます。
   `wifi-clear` で消去、`net` で状態表示。
3. どちらも無い場合は、オフライン表示のまま風景だけがアニメーションします
   （天気は「取得中」表示）。45 秒間 IP が取れないと設定用 AP が立ちます。

## 書き込み方法

`dist/` に書き込み用バイナリがあります。

- `fukuoka-weather-v2-merged.bin` … **これ 1 つで OK**。オフセット `0x0` に
  書き込む工場出荷イメージ（bootloader + パーティションテーブル + アプリ）。
- 個別ファイルも同梱: `bootloader-v2.bin`（0x2000）、
  `partition-table-v2.bin`（**0x9000**。v1 の 0x8000 から変更）、
  `fukuoka-weather-v2.bin`（アプリ単体、0x10000）。
- `SHA256SUMS.txt` に各ファイルのサイズと SHA-256。

```sh
pip install esptool
# merged イメージ（推奨）。flash_mode/size/freq はイメージ内ヘッダ済み
# （dio / 16MB / 80m）なので追加指定は不要です。qio 等で上書きしないで
# ください。
esptool.py --chip esp32p4 -p <PORT> write_flash 0x0 dist/fukuoka-weather-v2-merged.bin
# 個別に書く場合（ビルド生成の flasher_args と同じ指定）
esptool.py --chip esp32p4 -p <PORT> write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x2000 dist/bootloader-v2.bin 0x9000 dist/partition-table-v2.bin \
  0x10000 dist/fukuoka-weather-v2.bin
```

ポートは USB-C（Debug / USB Device 側）を接続して現れるシリアルポートです
（Linux: `/dev/ttyACM0`、macOS: `/dev/cu.usbmodem*`、Windows: `COMx`）。
v1 からの書き換えでは NVS 位置も変わるため、Wi-Fi 設定は引き継がれません
（有線 LAN は設定不要のままです）。完全に初期化したい場合は
`esptool.py --chip esp32p4 -p <PORT> erase_flash` してから書き込んでください。

> 注意: パーティション構成はカスタム（factory 6MB）です。merged イメージ
> での書き込みを推奨します。

### 書き込み後にポートが見えない場合

1. USB-C は Debug / USB Device 側のポートに挿してください
   （Host 側ポートではシリアルは現れません）。
2. ダウンロードモードに入れる: 電源ボタンを緑 LED が点滅するまで
   長押しします（M5Stack 公式手順）。この状態でポートが現れれば
   再書き込みできます。
3. 書き込み直後は一度 USB を抜き差しするか、電源ボタン短押しで
   リセットしてください。正常起動時はシリアルに
   `[boot] fukuoka-weather v2 app_main reached` から始まる
   `[boot]` マーカーと 5 秒ごとの fps ログが出ます。

## 操作方法

- **タップ**: 表示切替（全表示 → 最小表示 → 風景のみ → 全表示…）。
- **シリアルコンソール**（115200bps、USB）: 5 秒ごとに fps・三角形数・
  アリーナ使用量を出力。コマンド:
  - `weather clear|cloud|rain|snow|fog|thunder|auto` … 天気の見た目を強制
  - `time HH:MM|auto` … 時刻（空の色）を強制
  - `blades N|auto` … 草の本数を固定/自動調整
  - `ui 0|1|2`、`stats`、`wifi <SSID> <パスワード>`、`wifi-clear`、`net`

## 性能の見積もり（20fps 目標）

実機が無い環境で開発したため、**実機 fps は未実測**です。根拠は
sgfx-examples の CoreP4X 実測値（2026-12-19）です。

| 対象 | 実測 fps | 備考 |
|---|---|---|
| starter（立方体+トーラス、2 コア描画） | 約 120 | 本プロジェクトと同じボード層・ストリップ描画 |
| grassland3d（スパンシェーダー草・湖・樹木、480×480） | 24〜56 | 本作よりはるかに重い |
| 本作（設計値） | 目標 30 前後 | 下記 |

本作の 1 フレームは、画面内三角形 約 5,700（草 3,400 本のうち画面内分 +
地形 約 2,300 + 雲/空/降水）、カスタムシェーダーなし、頂点色による
ライティング焼き込み、2 コア描画 + 次フレーム構築のパイプライン化
（`hooks.present`）です。grassland3d の重い場面（24fps）より描画負荷は
明確に軽いため 20fps 以上が見込めますが、保証ではありません。
保険として、実測 fps が 26 を下回ると草の本数を自動で減らし
（最小 900 本）、44 を超えると増やす適応制御を入れています。
シリアルログの `weather: ... fps, blades ..., triangles ...` で
実機の値を確認できます。`blades 1200` のように固定もできます。

ホスト（PC）プレビューでの確認値: 三角形 5,743（脱落 0）、
レンダラーアリーナ 515KB / 640KB（PSRAM 配置）。

## ビルド方法

ESP-IDF **5.5.4 以降**（v2 は v5.5.7 でビルド。5.5.1 は ESP32-P4
リビジョン v3.x 非対応で、起動しないイメージになります）と
ShapoGFX のクローンが必要です。

```sh
git clone https://github.com/shapoco/shapo-gfx.git
export SHAPOGFX_PATH=$PWD/shapo-gfx
# ESP-IDF 5.5 を ~/esp/esp-idf に用意（または IDF_PATH を設定）
./build.sh        # ファームウェアをビルド
./run.sh [PORT]   # ビルドして書き込み
./monitor.sh [PORT]
./preview.sh -t 3 -c 2026-12-19T11:00 out.png   # PC プレビュー（PNG）
./preview.sh -w 63 -c 2026-12-19T14:00 rain.png # -w は天気コード
```

初回ビルド時に ESP Component Registry から M5GFX / M5Unified（0.3.1 固定）と
esp_wifi_remote 1.4.0 / esp_hosted 2.12.9（M5Stack 工場デモと同版）を取得
します。日本語フォントは生成済みヘッダ（`app/gen/font_jp.hpp`）を同梱して
いるので通常は再生成不要です。再生成は `assets/make_font.sh`
（Noto Sans CJK JP Bold サブセット、SIL OFL 1.1）。

> **ツールチェーン注意**: ESP-IDF 5.5.1 では (1) ESP32-P4 リビジョン
> v3.x 対応が無く CoreP4X（v3.2）で起動しないイメージになる、
> (2) 同梱 riscv32-esp-elf（esp-14.2.0_20241119）が ShapoGFX の PIE
> 行カーネルをアセンブルできない、(3) CPU 400MHz / PSRAM 200MHz の
> 設定が効かない、という問題があります。v2 の `dist/` バイナリは
> ESP-IDF v5.5.7（同梱ツールチェーン esp-14.2.0_20260121、PIE 有効、
> CPU 400MHz、PSRAM 200MHz）でビルドしています。ビルド後は生成
> `sdkconfig` に `CONFIG_ESP32P4_REV_MIN_FULL=300` /
> `CONFIG_ESP32P4_REV_MAX_FULL=399` があることを必ず確認してください。

## 構成

| パス | 内容 |
|---|---|
| `app/app.cpp` | 前面 UI（天気表示・アイコン・タップ・コマンド） |
| `app/scene.cpp` | 背景 3D（空・丘・草・雲・降水・適応品質） |
| `app/gen/font_jp.hpp` | 生成済み日本語フォント（16/20/24/28px + 数字 64px） |
| `main/network.cpp` | Ethernet / C6 Wi-Fi / 設定ポータル / SNTP / Open-Meteo |
| `components/board/` | sgfx-examples starter のボード層（パネル出力・タッチ） |
| `host/` | PC プレビュー（サンプル天気入り） |
| `dist/` | 書き込み用バイナリ + SHA256 |
| `previews/*.png` | プレビュー画像（昼/夕/夜/雨/雪/霧/雷/オフライン/アニメーション） |

## 既知の制限・未検証事項

- **実機未検証**: 開発環境に CoreP4X 実機が無いため、表示・Ethernet・
  C6 Wi-Fi・ポータルはビルド確認（v2 アプリ 1,612,592 バイト、6MB
  パーティションの 74% 空き、イメージヘッダの対応リビジョン
  v3.0〜v3.99 を確認済み）とホストプレビューまでです。特に
  ESP-Hosted の初期化（C6 未装着時の失敗の仕方）、AP/STA モード切替、
  Ethernet PHY の電源投入（M5Unified 初期化に依存）は実機確認が必要です。
  v2 では C6 未装着でも再起動ループしないよう ESP-Hosted の自動再起動を
  無効化し、Wi-Fi 初期化を起動 8 秒後の別タスクに遅延しています。
- C6 モジュールのスレーブファームウェア版数がホスト（esp_hosted 2.12.9）
  と合わない場合、Wi-Fi が初期化できないことがあります。その場合も
  有線 LAN は使えます。
- 設定用 AP はオープン（パスワードなし）です。設定完了後は自動で
  停止しますが、設定中は近くの人が接続できる点に注意してください。
- 天気アイコン・風景は天気コードからの推定で、雲量は Open-Meteo の
  `cloud_cover` を優先します。日の出/日の入りは当日の値を使います。
- Open-Meteo は非商用利用無料（CC BY 4.0、画面に帰属表示）。

## ライセンス・出典

- ShapoGFX / sgfx-examples starter: shapoco 氏（MIT / スターター同梱条件）。
- M5GFX / M5Unified: M5Stack（MIT）。
- ESP-IDF / esp_hosted / esp_wifi_remote: Espressif（Apache-2.0）。
- フォント: Noto Sans CJK JP Bold（SIL OFL 1.1）のサブセットから生成。
- 天気データ: Open-Meteo（CC BY 4.0）。
- CoreP4X のピン配置は M5Stack 公式ドキュメントと工場デモ
  （M5CoreP4X-UserDemo）のピンマップに基づきます。
