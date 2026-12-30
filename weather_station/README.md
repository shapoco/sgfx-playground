# 福岡市ウェザーステーション for M5Stack CoreP4X（v2）

> **v2（2026-12-19）**: 初版（v1）は ESP-IDF 5.5.1 でビルドしたため
> ESP32-P4 リビジョン v1.99 まで対応のイメージになり、CoreP4X の
> 実チップ（v3.2）では起動しませんでした（画面真っ暗・USB シリアル
> 消滅）。v2 は ESP-IDF v5.5.7 + `CONFIG_ESP32P4_REV_MIN_300=y`
> （対応 v3.0〜v3.99）で再ビルドし、パーティションテーブルを
> 0x9000 へ移動、C6 未装着時の ESP-Hosted 自動再起動を無効化、
> Wi-Fi 初期化を遅延・非致命化しています。
> その後、このリポジトリに移す際に ESP-IDF v5.5.4 でもビルドできるように
> し、内蔵 RAM の不足で画面が出ない問題などを修正しました。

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

## 動画

[![](./video_thumb.png)](https://x.com/shapoco/status/2134232398489436274)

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

ビルド済みバイナリは同梱していません。[ビルド方法](#ビルド方法)の準備をして、
`m5corep4x/run.sh [PORT]` でビルドと書き込みを行います。

ポートは USB-C（Debug / USB Device 側）を接続して現れるシリアルポートです
（Linux: `/dev/ttyACM0`、macOS: `/dev/cu.usbmodem*`、Windows: `COMx`）。
パーティション構成はカスタム（テーブルは 0x9000、factory 6MB）です。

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

## 性能（20fps 目標）

実機での実測値（2026-12-24、ESP-IDF 5.5.4、天気コード 2）は、起動直後が
約 6 fps、草の本数が 846 本まで自動で減った後（約 40 秒後）が約 12.4 fps で、
目標の 20 fps には届いていません。以下は実機が無い環境で開発したときの
見積もりです。根拠は sgfx-examples の CoreP4X 実測値（2026-12-19）です。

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
（900 本を下回るまで）、44 を超えると増やす適応制御を入れています。
シリアルログの `weather: ... fps, blades ..., triangles ...` で
実機の値を確認できます。`blades 1200` のように固定もできます。

ホスト（PC）プレビューでの確認値: 三角形 5,743（脱落 0）、
レンダラーアリーナ 515KB / 640KB（PSRAM 配置）。

## ビルド方法

ESP-IDF **5.5.4 以降**（v5.5.4 で動作確認。5.5.1 は ESP32-P4
リビジョン v3.x 非対応で、起動しないイメージになります）と
ShapoGFX のクローンが必要です。

```sh
git clone https://github.com/shapoco/shapo-gfx.git
export SHAPOGFX_PATH=$PWD/shapo-gfx
# ESP-IDF 5.5 を ~/esp/esp-idf に用意（または IDF_PATH を設定）
m5corep4x/build.sh             # ファームウェアをビルド
m5corep4x/run.sh [PORT]        # ビルドして書き込み
m5corep4x/monitor.sh [PORT]    # シリアルログとコマンド入力
./preview.sh -t 3 -c 2026-12-19T11:00 out.png   # PC プレビュー（PNG）
./preview.sh -w 63 -c 2026-12-19T14:00 rain.png # -w は天気コード
make -C web serve   # ブラウザ版（要 Emscripten）: http://localhost:8000/
```

初回ビルド時に ESP Component Registry から M5GFX / M5Unified（0.3.1 固定）と
esp_wifi_remote 1.4.0 / esp_hosted 2.12.9（M5Stack 工場デモと同版）を取得
します。日本語フォントは生成済みヘッダ（`app/model/font_jp.hpp`）を同梱して
いるので通常は再生成不要です。再生成は `./make_models.sh`
（Noto Sans CJK JP Bold サブセット、SIL OFL 1.1）。

> **ツールチェーン注意**: ESP-IDF 5.5.1 では (1) ESP32-P4 リビジョン
> v3.x 対応が無く CoreP4X（v3.2）で起動しないイメージになる、
> (2) 同梱 riscv32-esp-elf（esp-14.2.0_20241119）が ShapoGFX の PIE
> 行カーネルをアセンブルできない、(3) CPU 400MHz / PSRAM 200MHz の
> 設定が効かない、という問題があります。ESP-IDF v5.5.4 以降
> （同梱ツールチェーン esp-14.2.0_20260121）を使ってください。ビルド後は
> 生成 `m5corep4x/sdkconfig` に `CONFIG_ESP32P4_REV_MIN_FULL=300` /
> `CONFIG_ESP32P4_REV_MAX_FULL=399` があることを必ず確認してください。

## 構成

| パス | 内容 |
|---|---|
| `app/app.cpp` | 前面 UI（天気表示・アイコン・タップ・コマンド） |
| `app/scene.cpp` | 背景 3D（空・丘・草・雲・降水・適応品質） |
| `app/model/font_jp.hpp` | 生成済み日本語フォント（16/20/24/28px + 数字 64px） |
| `assets/` | 日本語フォントのサブセットとライセンス |
| `make_models.sh` | フォントヘッダの再生成 |
| `m5corep4x/` | CoreP4X 用の ESP-IDF プロジェクト（`config.hpp`、`sdkconfig.defaults`、スクリプト） |
| `m5corep4x/main/network.cpp` | Ethernet / C6 Wi-Fi / 設定ポータル / SNTP / Open-Meteo |
| `m5corep4x/components/board/` | sgfx-examples starter のボード層（パネル出力・タッチ） |
| `host/`、`preview.sh` | PC プレビュー（サンプル天気入り） |
| `web/` | ブラウザ版 |
| `previews/*.png` | プレビュー画像（昼/夕/夜/雨/雪/霧/雷/オフライン/アニメーション） |

## 既知の制限・未検証事項

- **Wi-Fi は実機未検証**: 実機（ESP-IDF 5.5.4 でビルド）では起動、Ethernet での
  天気取得、シリアルコマンド、C6 未装着時に再起動せず動作を続けることを
  確認しました。C6 モジュールを使う Wi-Fi 接続、設定用 AP とポータルは
  未確認です。C6 未装着でも画面や Ethernet を妨げないよう、Wi-Fi 初期化は
  起動 8 秒後に別タスクで行います。このとき `sdmmc_card_init failed` が
  並びますが、未装着時の正常な動きです。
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
  ライセンス文は [assets/NotoSansCJKjp-OFL.txt](assets/NotoSansCJKjp-OFL.txt)。
- 天気データ: Open-Meteo（CC BY 4.0）。
- CoreP4X のピン配置は M5Stack 公式ドキュメントと工場デモ
  （M5CoreP4X-UserDemo）のピンマップに基づきます。
