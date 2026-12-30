# Midnight Carousel

A 93-second showcase of [ShapoGFX](https://github.com/shapoco/shapo-gfx) for the M5Stack
CoreP4X (ESP32-P4, 480x480): a carousel on a frozen lake at night. Its lamps come on, it
turns, its horses wake, leap off and gallop over the ice, take to the sky under the aurora,
and the show ends in fireworks. Then it starts over.

![Sixteen moments of the show](screenshots.jpg)

*Pictures of the preview on the PC, which steps through the show at a fixed 30 frames per second.
The board reaches about 17; see [Speed](#speed).*

Everything is drawn by the CPU, 24 rows at a time in internal RAM (the chip's PPA copies them to the
panel's framebuffer), without a depth buffer of the size of the screen. Drag to turn the camera (it swings back after five seconds), tap for a
firework.

## Video

[![](./video_thumb.png)](https://x.com/shapoco/status/2135973899804500306)

## What it shows

| Seconds | Shot | ShapoGFX |
|---|---|---|
| 0 | The dark lake, the lights | Vector picture with a gradient (`svg2cpp`), compressed textures, LVGL fonts |
| 13 | Mirror of Ice | Layers, a custom span shader: snow, cracks, bent mirror image, light of the lamps |
| 24 | Depth of Field | `DepthOutput` and the parameters of `DepthOfField`; the blur itself is a variant in `app/blur.cpp`, faster than that of ShapoGFX 1.29 |
| 35 | Baked Light | A carousel of 1,024 triangles (512 and 336 from afar) with light path traced in Blender (Cycles) |
| 46 | Skinned Horses | `gltf2cpp`, `rig::Instance`: 8 skeletons of 24 joints, two motions blended |
| 54 | Shadow Map | `DepthMap` seen from the carousel's heart, `DepthMapWalker` in the ice |
| 64 | Two Cores | `app::hooks.present`: one core builds the next picture while the other draws |
| 76 | Fireworks | Additive lines, points and glows, mirrored in the ice; the horses ring the carousel and gather over its spire |

## Build

```sh
export SHAPOGFX_PATH=/path/to/shapo-gfx   # a clone of the library, 1.32.0 or newer
export IDF_PATH=/path/to/esp-idf          # 5.5.4, for the firmware only

./preview.sh -t 20 out.png                # the picture at 20 seconds, on the PC
tools/shots.sh out.png 4 8 20 30 50 70    # several seconds side by side, four per row (after preview.sh)

cd m5corep4x
./build.sh                                # the firmware
./run.sh [PORT]                           # build and flash
./monitor.sh [PORT]                       # the log; also takes the commands of app/app.cpp ("seek 58", "hold 1", "stats")
```

`make -C web serve` builds the show for the browser (needs Emscripten) and serves it at
<http://localhost:8000/>. On the CoreP4X with other versions of ESP-IDF, read the pitfalls of the board
in the `AGENTS.md` of
[starter/m5corep4x](https://github.com/shapoco/sgfx-examples/tree/main/starter/m5corep4x) first.

The generated headers are in `app/model/`, so Blender is only needed to change a model:
`./make_models.sh` runs the Blender scripts (made with Blender 4.0.2; about 8 minutes on 16 threads) and converts
what they write (Node.js, and Python 3 with numpy, Pillow and fontTools).

There are no downloaded models or pictures: the horses are sculpted from distance functions,
and carousel, mountains and village are built by the scripts. The font is Cinzel
(`assets/fonts/`, SIL Open Font License).

## Speed

Measured on the board on 2026-12-24 with ShapoGFX 1.29.0 over a whole round (`tools/round.sh`; each figure is a mean
over about 1.4 seconds, "lowest" is the lowest of them): 17.6 frames per second on average.

| Seconds | Mean | Lowest |
|---|---|---|
| 0-13 | 21.4 | 18.1 |
| 13-24 Mirror of Ice | 15.7 | 15.1 |
| 24-35 Depth of Field | 16.2 | 15.5 |
| 35-46 Baked Light | 15.7 | 14.8 |
| 46-54 Skinned Horses | 17.1 | 15.2 |
| 54-64 Shadow Map | 15.1 | 14.5 |
| 64-76 Two Cores | 20.7 | 17.0 |
| 76-93 Fireworks | 17.0 | 14.8 |

What made it faster (7 to 12 fps at first):

- **Few seams in the texture coordinates, triangles in cache order** (`assets/meshopt.py`): the
  horse of 419 triangles needs 361 vertices computed instead of 937.
- **The aurora is painted into the panorama**, 32 columns per frame, instead of being blended
  over it (29 ms).
- **The ice computes light, snow and shadow once per 2 x 2 pixels**, only the mirror image for each.
- Smaller textures from afar, coarse horses beyond 12.5 m, lamps at exactly 1.0 (an untinted
  texture is copied, not multiplied).
- **Depth of field**: the rows beside a strip come from the picture before (rendering single rows
  walks the whole scene each time), and four pixels share a blurred one (28 -> 20 ms).
- **The texture coordinates of the horse turned by 90 degrees**, so that its length runs along the
  rows of its texture: the close-up went from 14 to 17 fps. Fewer cache lines read from PSRAM are the
  likely reason; it has not been tested apart from the rest of the unwrapping.
- **Captions and logo are drawn once** into surfaces at the start (the logo took 9 ms per frame).
- Horses and eighths of the carousel out of view are left out.

A 512 KB L2 cache was tried and leaves too little internal RAM for the strips.

## Files

| Path | What |
|---|---|
| `app/` | The application, for the board, the preview and the browser alike: `show.cpp` (the scene, its cameras and timeline), `ice.cpp` (the shader of the ice), `blur.cpp` (depth of field) |
| `app/model/` | Generated: models, textures, fonts, logo |
| `assets/`, `make_models.sh` | Blender scripts, the font, conversion |
| `host/`, `preview.sh` | The preview on the PC, which writes PNG files |
| `m5corep4x/` | The ESP-IDF project; `main/` and `components/board/` are the board layer of the CoreP4X starter of [sgfx-examples](https://github.com/shapoco/sgfx-examples) |
| `web/` | The web page |
| `tools/` | `try.sh` (preview, build, flash, measure), `round.sh` (frame rate of each shot), `bench.sh` (what each feature costs), `board.py` (commands to the board; needs pyserial), `shots.sh`, `vcache.py` |
