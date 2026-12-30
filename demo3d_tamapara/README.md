# demo3d (Tamagotchi Paradise 版)

ShapoGFX の [demo3d](https://github.com/shapoco/sgfx-examples/tree/main/demo/demo3d) を
Tamagotchi Paradise (バンダイ、2025 年。Sonix SNC73410、Cortex-M3 96 MHz、FPU 無し、SRAM 128 KB、
128x128) で動かす試作です。純正ファームウェアは残したまま、空いている Flash にプログラムを書き、
ホーム画面で **A と C を約 2 秒押す**と起動します。

実機で動作を確認しています (2026-12-25)。

## 動画

[![](./video_thumb.png)](https://x.com/shapoco/status/2136303765787734471)

## 操作

| 操作 | |
|---|---|
| A / C | 前 / 次のシーン (何もしなければ 20 秒ごとに次へ) |
| ダイヤルを回す | カメラワークを変える |
| B | 情報表示 (シーン名、アリーナ、三角形とスパンの数) |
| ダイヤルを 2 秒長押し | たまごっちに戻る |

本体上部の接点の UART (460800 bps) に 2 秒ごとに統計が出ます。

## ビルドと書き込み

要るもの: 自分の本体から [Paramix Studio](https://github.com/mameise/Paramix-Studio) で読み出した
16 MB の Flash のバックアップ、3.3 V の UART ドングル、`arm-none-eabi-gcc` (13 で確認)、`cmake`、
`ninja`、`node`、環境変数 `SHAPOGFX_PATH`、隣に clone した `sgfx-examples` (別の場所なら
`SGFX_EXAMPLES_PATH`)。

```sh
./make_bin.sh path/to/backup.bin    # 省略時は roms/golden.bin -> roms/demo3d.bin
```

Paramix Studio で `roms/demo3d.bin` を開き、"Device" → 本体をダウンロード画面にする (Planet、A、
Connect、Download、Download) → Connect → "Write new ROM to the device" ("Only write changes" に
チェック) で書き込みます。

- 電池は新しいものを使い、書き込み中は電池もケーブルも外さないでください。
- **元に戻す**: バックアップを同じ手順で書きます。または
  `node tools/mkrom.js --rom roms/demo3d.bin --remove --out roms/restored.bin` で作った ROM を書きます。
- **画面が青**: Flash 部が読めません。**赤**: 実行中の異常です。どちらもダイヤルの 2 秒長押しで
  純正に戻ります。戻らなければ電池を抜いてください。
- TexBreakout のたまパラ版とは同じ場所を使うので、両方は入りません (組み込むと置き換わります)。

## 実装

シーン (`demo3d/app/` の 4 つ) は `sgfx-examples` のものをそのまま使います。`demo3d::Demo` は
128x128 では文字が重なるので、`show.cpp` に置き換えています (ロゴは出しません)。

| | |
|---|---|
| ShapoGFX の設定 | `SHAPOGFX3D_FIXED_POINT=1`、`SHAPOGFX3D_COMPACT_RECORDS=2`、`SHAPOGFX3D_SHADER=1` |
| SRAM 128 KB | アリーナ 72 KB (ピーク約 64 KB)、シーンの状態 25 KB、表示中のシーンのよく読む定数 12.5 KB、16 行の帯 2 枚 8 KB、スタック 4 KB (使用約 2.9 KB) |
| PRAM 64 KB | ハードウェア層、libgcc、`pram_hot.ld` のコードと定数 |
| Flash 部 | 残りのコード、メッシュ、テクスチャ。約 400 KB。16 KB のキャッシュ越しに読む |

Flash の窓は 1 回のキャッシュミスに約 6 µs かかるので、よく使うものを 2 か所に置いています。

- `pram_hot.ld`: 全シーンに効くコードと定数。PRAM に常駐します。`hw/` と `plat_c.c` は `-Os` で小さくし、
  その分をここに使います (他は `-O3`)。
- `sram_scene0.ld` 〜 `3.ld`: シーンごとの定数 (テクスチャ、頂点など)。4 シーン分を SRAM の同じ番地に
  重ねてリンクし、シーンを切り替えるときに `show.cpp` が Flash から写します。

どちらも `tools/pick_hot.sh` がキャッシュミスの多い順に選びます。シーン、ShapoGFX、コンパイラを
変えたときや、PRAM が 64 KB を超えたときに実行し直してください (約 1 分)。`toolchain.cmake` の
最適化オプションを変えたときは、先に `build/` を消してください (CMake のキャッシュに残ります)。

## 速度

単位は fps。見積もりは `tools/measure.sh` (要 `pip install unicorn pillow`) の値で、1 命令 1.5 クロック、
キャッシュミス 1 回 6.2 µs とみなしています。

| シーン | 最初の版: 見積もり | 最初の版: 実機 | 現在の版: 見積もり | 現在の版: 実機 |
|---|---|---|---|---|
| Plant by the window | 9.8 | 10.0〜10.7 | 10.2 | 10.3〜10.9 |
| Snowy mountain | 12.8 | 13.3〜14.8 | 13.8 | 14.3〜15.8 |
| Nightmare city | 8.4 | 8.6〜9.4 | 8.8 | 9.1〜9.8 |
| Arowana tank | 11.1 | 10.7〜11.2 | 11.8 | 11.3〜11.8 |

最初の版からの変更は、`-O3`、`hw/` の `-Os`、シーンごとの定数の SRAM への常駐 (帯を 32 行から 16 行、
スタックを 8 KB から 4 KB にして空けた) です。描画結果は変わりません。

## ライセンス

**このディレクトリだけ GPL-3.0-or-later です** ([LICENSE](LICENSE)、[hw/NOTICE.md](hw/NOTICE.md))。
ハードウェア層が Paramix Studio (mameise 氏) から派生しているためです。純正ファームウェアを含む
ダンプと、出来た ROM は配布しないでください (`roms/` は `.gitignore` に入れてあります)。
