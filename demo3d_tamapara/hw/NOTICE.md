# Notice: このディレクトリの出どころ

`demo3d_tamapara/` 以下は全て GNU General Public License バージョン 3 またはそれ以降
(`../LICENSE`) で配布する。このディレクトリのハードウェア層が、mameise 氏の
**Paramix Studio** (https://github.com/mameise/Paramix-Studio、GPL-3.0-or-later)
バージョン 1.7.2、コミット 4c6cc18005ecb8447bdf05a394bfd0e350bd7ca3 から派生しているため。

ファイルは TexBreakout のたまパラ版 (`impl/tamapara/`、GPL-3.0-or-later) のもので、元は Devour Sphere のたまパラ版 (https://github.com/shapoco/devour-sphere の
`impl/tamapara/`、GPL-3.0-or-later、コミット 43307d2)。このディレクトリでの変更は無い。

| ファイル | Paramix Studio での出どころ | 変更 |
|---|---|---|
| `io.h`、`flash.h`、`flash.c`、`disp_power.h` | `doom/src/pdoom/dev/` | 無し |
| `hw.c` | `doom/src/pdoom/dev/hw.c` | DOOM の設定ブロックとプレイ時間のカウンタを削除。`hw_tone()` は新しい周期がカウンタより短ければカウンタを戻す (`emu/src/emu/hw.c` の TONE_SAFE)。`hw_px_raw()` は `LCD_STREAM` で 1 回の SPI 転送にまとめる。`LCD_DMA` で帯を DMA で送る `hw_px_dma_start()` / `hw_px_dma_wait()` (Devour Sphere で追加) |
| `hw.h` | `doom/src/pdoom/dev/hw.h` | `hw_encoder()` と DMA の関数を追加、FAST_LCD のスイッチを廃止 (常に有効) |
| `paraclock.h`、`paraback.h` | `emu/src/emu/` | 無し |
| `stub_tpl.bin` | `emu/stub_tpl.bin` | 無し (ランチャのテンプレート。ビルド方法は Paramix Studio の `emu/README.md`) |

`hw.c` と `disp_power.h` のレジスタ列は、mameise 氏がたまパラ自身のファームウェアと
Flash ユーティリティから追跡し、実機で確かめたもの。Sonix の SDK に由来するものは無い。

`hw/` の外のファイルも、`show.*`、`config.hpp` などを除いて、TexBreakout と Devour Sphere のたまパラ版 (同じく GPL-3.0-or-later) を元にしている:
`tools/mkrom.js` (ランチャの組み込みは Paramix Studio の `src/emu.js`、`src/feld.js` に倣う)、
`tools/pram_pick.py`、`tools/sim.py` (Paramix Studio の `emu/test/devemu.py` の方式)、`main.cpp`、`plat_c.c`、
`link.ld`。Flash の窓の移動は Paramix Studio の DOOM
(`doom/src/pdoom/dev/paradise.c` の DOOM_FREE) の手順に倣った。

demo3d のシーン (sgfx-examples の `demo/demo3d/app/`) と ShapoGFX は、それぞれのライセンスのまま。
このディレクトリはそれらを参照してリンクするだけで、含まない。
