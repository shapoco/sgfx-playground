# demo3d (RP2350 DVI-D 出力版)

ShapoGFX の [demo3d](https://github.com/shapoco/sgfx-examples/tree/main/demo/demo3d) を
Raspberry Pi Pico 2 (RP2350、Cortex-M33 x2、SRAM 520 KB) で動かし、HSTX から DVI-D
で出力します。画面は 320x240 で描き、拡大して表示します。解像度は起動時に GPIO20 で選びます。

| GPIO20 | 出力 | 画面 | clk_sys | コア電圧 |
|---|---|---|---|---|
| High (開放) | 640x480@60Hz | 縦横 2 倍 | 312 MHz | 1.25 V |
| Low (GND) | 1280x720@60Hz | 縦横 3 倍、左右に 160 px ずつの黒帯 | 372 MHz | 1.30 V |

どちらも定格 (150 MHz) を超えるオーバークロックです。1280x720 は特に余裕が少ないので、映らない、
または不安定なときは 640x480 を使ってください。

![4 つのシーン](screenshots.jpg)

*HDMI キャプチャで取り込んだ画面 (640x480)*

## 動画

[![](./video_thumb.png)](https://x.com/shapoco/status/2136748408815972723)

## 配線

DVI-D のピン配置は [LcdTap](https://github.com/shapoco/lcdtap) (Pico-DVI-Sock) と同じです。

| GPIO | 信号 |
|---|---|
| 12 / 13 | D0+ / D0- (青、同期) |
| 14 / 15 | CK+ / CK- |
| 16 / 17 | D2+ / D2- (赤) |
| 18 / 19 | D1+ / D1- (緑) |
| 20 | 解像度の選択 (Low にするなら GND へ。内部プルアップ。起動時だけ読む) |
| 28 | タクトスイッチ (もう一方は GND。内部プルアップ) |

スイッチを押すと次のシーンに進みます。押さなくても 20 秒ごとに進みます。

## ビルドと書き込み

要るもの: `arm-none-eabi-gcc`、`cmake`、`ninja`、Pico SDK 2.3 以降 (環境変数 `PICO_SDK_PATH`、既定は
`~/pico/pico-sdk`)、環境変数 `SHAPOGFX_PATH`、隣に clone した `sgfx-examples` (別の場所なら
`SGFX_EXAMPLES_PATH`)。

```sh
./build.sh      # build/demo3d.uf2 と build/demo3d.elf
./run.sh        # ビルドして、デバッグプローブ (CMSIS-DAP、OpenOCD) で書き込む
./monitor.sh    # ログ (SEGGER RTT、デバッグプローブ経由)
```

デバッグプローブが無ければ、BOOTSEL を押しながら USB に繋いで `build/demo3d.uf2` をコピーします。

## 実装

`main.cpp` が両コアで描画し、`dvi_out.cpp` が画面を出します。シーンと画面の表示は `sgfx-examples` の
`demo3d::Demo` をそのまま使っています。

### 走査

走査は DMA の 2 チャネルだけで進み、CPU も割り込みも使いません。片方のチャネルが表から記述子
(行の頭のコマンド、画素の行) を 1 つずつもう片方のレジスタに書き、それが HSTX の FIFO に送ります。

- **縦の拡大**: 表の中で、同じ行を 2 回または 3 回ずつ指します。
- **横の拡大**: 画素を 16 ビットずつ送ると、DMA が 32 ビットのバスの上下に同じ値を複製するので、
  1 ワードに同じ画素が 2 つ並びます。HSTX は 1 ワードを 16 ビットずつ回しながら 2 回または 3 回
  使います (何度回しても同じ画素です)。
- **黒帯**: 行の頭のコマンド列に含まれる、黒の繰り返しです。
- **バイト順**: ShapoGFX の既定の `RGB565_SWAPPED` で描き、DMA の `BSWAP` で戻します。

### ストリップの入れ替え

画面は 8 行のストリップ 30 個で、バッファは 32 個あります。30 個が走査され、2 つのコアが残りを
1 個ずつ取って描きます。描き終わると、表のその位置の行のアドレスを書き換えて入れ替えます
(画素はコピーしません)。外れたバッファは、走査がそこを離れたことを DMA の読み出し位置で
確かめてから、次の描画に使います。バッファの管理は `shapoco::gfx2d::StripQueue` です。

描きかけのバッファが画面に出ることはありません。ただし描画と走査は同期しないので、走査が描画を
追い越した位置に、前のフレームとの境目が見えることがあります (テアリング)。なくすには 2 画面分
(307 KB) が必要で、RAM に入りません。

### RAM

| | |
|---|---|
| ストリップ 32 個 | 160 KB |
| レンダラとシーンのコードなど (`.data`) | 167 KB |
| レンダラのアリーナ (ヒープ) | 104 KB |
| 走査の表 (1280x720 の大きさ) | 23 KB |
| その他 (シーンの状態、core1 のスタックなど) | 38 KB |

モデル (メッシュとテクスチャ) は Flash に置き、16 KB の XIP キャッシュ越しに読みます。

## 速度

単位は fps。実機で各シーンの 3 通りのカメラワークを通して (640x480 は約 5 分半、1280x720 は約 4 分)
測った、5 秒ごとの平均の範囲です
(2026-12-26、ShapoGFX 1.32.0)。

| シーン | 640x480 | 1280x720 | アリーナの最大使用量 |
|---|---|---|---|
| Plant by the window | 39.8〜54.2 | 47.3〜60.1 | 55 KB |
| Snowy mountain | 39.1〜46.6 | 51.3〜59.0 | 77 KB |
| Nightmare city | 35.4〜41.0 | 42.1〜54.8 | 78 KB |
| Arowana tank | 43.9〜56.2 | 45.6〜60.1 | 80 KB |

走査の DMA による低下は 1〜2% です (640x480 の試作で DMA を止めて比較)。

## ライセンス

`clocks.cpp` と `dvi_out.cpp` のクロックと HSTX の設定は、LcdTap (MIT License) を元にしています。
`dvi_out.cpp` の HSTX のコマンド列と同期信号には、Raspberry Pi の [pico-examples](https://github.com/raspberrypi/pico-examples)
(`dvi_out_hstx_encoder`、BSD-3-Clause) に由来する部分があります。ライセンス文は [pico-examples-LICENSE.txt](pico-examples-LICENSE.txt) です。
