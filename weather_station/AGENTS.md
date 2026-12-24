# Working in this project (for coding agents)

The **Fukuoka weather station** for the M5Stack CoreP4X (ESP32-P4, 480x480
touch panel, 32 MB PSRAM), ESP-IDF 5.5.4+ (v2 built with v5.5.7; 5.5.1
has no ESP32-P4 rev3 support and produces an image the CoreP4X's v3.2
chip refuses to boot), built with ShapoGFX. The background is
a real-time 3D meadow at grass height (distant shaded hills, thousands of
individual grass blades, weather/time-of-day driven sky, clouds and
precipitation); the foreground is Fukuoka City weather from Open-Meteo in
white outlined Japanese text. It started as a copy of `starter/m5corep4x` of
[sgfx-examples](https://github.com/shapoco/sgfx-examples). Network services
(Ethernet, optional C6 Wi-Fi via ESP-Hosted, provisioning portal, SNTP,
Open-Meteo fetch) live in `m5corep4x/main/network.cpp`; the scene is `app/scene.cpp`,
the UI `app/app.cpp`. See README.md (Japanese) for operation.

Read `$SHAPOGFX_PATH/AGENTS.md` first: what the library can and cannot do, where its
documentation is, and recipes. `SHAPOGFX_PATH` must point at a clone of
https://github.com/shapoco/shapo-gfx.

## Layout

| Path | What | Edit? |
|---|---|---|
| `app/` | The application: everything that is drawn. ShapoGFX and standard C++ only. Every `.cpp` here is built for the board and for the preview. | **Yes, this is the work** |
| `app/app.hpp` | The three entry points (`setup`, `update`, `draw`) and what the app may ask of the platform | Extend as needed |
| `m5corep4x/config.hpp` (and `host/config.hpp`) | `DRAW_CORES` and `STRIP_ROWS` | To tune |
| `m5corep4x/main/main.cpp` | Entry point on the board. Board-only services (Wi-Fi, HTTP, time, sensors) start here. | When the app needs such services |
| `host/main.cpp` | Entry point of the preview on the PC | When `app.hpp` gains platform functions or inputs |
| `web/` | The same application for a browser (`make -C web`, needs Emscripten): `web/site/` is a page that runs it. `make -C web check` runs it in Node. | No (`web/Makefile` for ShapoGFX options) |
| `m5corep4x/components/board/` | Panel output, touch, serial console, frame loop | No |
| `m5corep4x/sdkconfig.defaults`, `host/CMakeLists.txt` | Build options, kept in step with each other | For ShapoGFX options |

## Loop

1. Write the application in `app/`.
2. `./preview.sh -t 5 out.png` builds it for the PC and writes the frame at 5 seconds.
   **Open the PNG and look at it.** `./preview.sh -n 4 -i 2 out.png` writes four frames
   2 seconds apart (`-g 2` puts them on one sheet, two per row; `-a` makes one animated PNG); `-p X,Y` holds a touch down, `-b LA` buttons; `-c 2026-12-19T21:00` sets the clock. `-z WxH` sets another screen size, `-x 'LINE'` sends a line to `app::hooks.command`, `-o X,Y` is a mouse hovering.
   Repeat until the picture is right. When the screen depends on data (weather, sensor
   values), add options to `host/main.cpp` that feed sample data, and look at each case.
3. `m5corep4x/build.sh` builds the firmware (ESP-IDF from `$IDF_PATH`, default `~/esp/esp-idf`).
   Use the script, not plain `idf.py build`: it reconfigures first, without which a
   newly added source file is silently left out.
4. `m5corep4x/run.sh [PORT]` flashes, `m5corep4x/monitor.sh [PORT]` shows the log: frames per second
   and the time per frame every 5 seconds, plus what the app prints.

If no board is attached, stop after step 3 and say that the firmware was built but
not run.

## Rules of the application code

- `app::update()` runs once per frame; `app::draw()` runs once per **strip** (12 times
  per frame with 40 rows), each time clipped to other rows. Compute in `update()`,
  only read in `draw()`. Drawing calls take screen coordinates.
- No `malloc` / `new` per frame. Take memory once in `app::setup()` with
  `platform::alloc()`: `Memory::FAST` for renderer arenas, `Memory::LARGE` for big
  buffers (off-screen surfaces, decoded pictures).
  Internal RAM is the scarce one: about 300 KB are free when `setup()` runs with one
  drawing core and about 200 KB with two (measured with strips of 40 rows); PSRAM
  has 32 MB.
- Keep `app/` free of ESP-IDF and M5 headers, or the preview stops building. What the
  app needs from the board (weather data, sensor values, settings) goes through
  functions declared in `app.hpp`: the app declares e.g.
  `void app::setWeather(const Weather &)`, `m5corep4x/main/` calls it from a task when new data
  arrived, and `host/main.cpp` calls it with sample data so that the preview shows the
  same screens. Copy the data under a lock or swap a pointer; `draw()` may be running.
- Wall-clock time: `platform::localTime()`, not `std::time()`. It is false until the
  clock is set, so draw something sensible for that case. On the board, `m5corep4x/main/` sets the
  clock (SNTP or the RTC) and the time zone (`setenv("TZ", "JST-9", 1); tzset();`); in
  the preview, `-c` chooses the moment.
- Board services start in `startServices()` of `m5corep4x/main/main.cpp`, which runs after the
  board is up (`board::run()` never returns, so code after it never runs).
- Assets are converted at build time with the tools in `$SHAPOGFX_PATH/bin`
  (`img2cpp`, `gltf2cpp`, `svg2cpp`). Put sources and a script that regenerates the
  headers in `assets/`, and the generated files in `app/model/`. A generated header
  defines its data (`static const`): include each from exactly one `.cpp`
  (an `assets.cpp` that exposes pointers), or the data is in flash once per includer.
- Both builds compile every `.cpp` directly in `app/` (not in subdirectories), so
  generated headers in `app/model/` are only compiled where they are included.
- Fonts: `$SHAPOGFX_PATH/bin/font2cpp --size 18 --size 32 --name Jp --chars-from
  'app/*.cpp' Font.ttf app/model/font_jp.hpp` converts a TTF for exactly the characters
  the sources contain (plus ASCII); include the header wherever text is drawn and
  `g.setFont(&fonts::Jp32)`. It needs Node.js (it runs `lv_font_conv` through `npx`).
  Run it again when the strings change; text that arrives at run time needs its
  characters named with `--chars` or `--range`, and a full CJK range is megabytes.
- Placing text: `g.setTextAlign(TextAlign::CENTER)` or `RIGHT` makes `drawString(x, y,
  ...)` center each line on `x` or end it there. The line box of a font is taller
  than its letters; to center vertically or to fit a box, use the ink box of
  `g.textMetrics(str)` (`inkX`, `inkY`, `inkWidth`, `inkHeight`).
- Flash budget: a full-screen 480x480 picture in a 16-bit format is 460 KB. The app
  partition of this configuration is 1.5 MB (three such pictures); for more, add a
  `m5corep4x/partitions.csv` with a larger factory partition (the flash is 16 MB) and select it
  in `m5corep4x/sdkconfig.defaults`.
  Or keep pictures compressed: `img2cpp --compress` (typically a fifth to a half
  of the size) and `shapoco::gfx2d::decompress()` (`shapoco/gfx2d/compressed.hpp`)
  into memory from `platform::alloc(bytes, Memory::LARGE)` in `setup()`, or when the
  screen changes (a full-screen picture takes on the order of 0.1 s to expand).
- Input: this board has a touch panel (`Frame::pointer`) and no buttons
  (`Frame::buttons` is always 0).
- With `DRAW_CORES = 2` in `m5corep4x/config.hpp` (and `host/config.hpp`), `draw()` runs on both cores at once: per-core
  state must be indexed by `core`, and a `Graphics3D` needs
  `Config::renderContexts = 2`.

## Optional entry points (`app::hooks`) on this board

An application assigns them in `app::setup()`; `app.hpp` says what each is for.

- `command`: lines typed in `m5corep4x/monitor.sh` (the USB serial console) reach it, read
  without waiting once per frame before `update()`.
- `present`: with `DRAW_CORES = 2`, `update()` of the next frame runs on core 0 while
  core 1 already draws the current one; `present()` is called when no `draw()` runs.
- `frameRows`: only those rows are drawn and sent; the panel keeps the others.
- `beginStream` / `drawStream`: ignored (the panel output is not a `StripQueue`);
  `draw()` is always used.
- `platform::drawFrame()` works inside `setup()`: the panel is up by then.

`m5corep4x/main/main.cpp` also passes two options of the board layer, which a `config.hpp`
turns on with `#define APP_CONFIG_NO_FRAME_YIELD 1` (no sleep to the next tick after
each frame: half a millisecond per frame, taken from the other tasks of core 0) and
`#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 1` (the scratch memory of the 2D
contexts, some 17 KB per drawing core, out of the internal RAM). See `board::App` in
`m5corep4x/components/board/board.hpp`.

## Options of ShapoGFX

Options are set in two places that must agree: `m5corep4x/sdkconfig.defaults` (board,
`CONFIG_SHAPOGFX...`, see `$SHAPOGFX_PATH/Kconfig`) and `host/CMakeLists.txt` (preview,
`set(SHAPOGFX... 1 CACHE STRING "" FORCE)` before `add_subdirectory`). For example,
custom shaders need `CONFIG_SHAPOGFX3D_SHADER=y` and `SHAPOGFX3D_SHADER` 1. Delete
`sdkconfig` after changing `m5corep4x/sdkconfig.defaults`.

## Things that go wrong on this board

- **Network:** the ESP32-P4 has no radio. The CoreP4X has Ethernet on board; Wi-Fi
  exists only with the optional Stamp-AddOn C6 module (sold separately, on SDIO),
  through `esp_wifi_remote` / `esp_hosted`. Ask which one the user has; default to
  Ethernet. M5Stack's page (https://docs.m5stack.com/en/core/CoreP4X) lists the pins
  of the Ethernet PHY (IP101, RMII) but, as of 2026-12-19, neither its address nor the
  SDIO pins of the Wi-Fi connector; do not reuse the Tab5's. No network code has been
  run with this starter: say that yours is untested unless it ran on the board.
- **M5GFX / M5Unified are pinned to 0.3.1** in `m5corep4x/components/board/idf_component.yml`
  because the panel output reaches into M5GFX internals. Do not bump them casually.
- **Do not draw with `M5.Display`** once the frame loop runs: the panel belongs to the
  board component. Everything on screen goes through `app::draw()`.
- **The watchdog is off** and `update()` / `draw()` run on core 0 (and core 1 with two
  drawing cores). Long work (HTTP, JSON parsing, file access) belongs in its own
  FreeRTOS task, never in `update()` or `draw()`.
