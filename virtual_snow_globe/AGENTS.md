# Working in this project (for coding agents)

The **Christmas Eve virtual vignette** for the M5Stack CoreP4X
(ESP32-P4 rev v3.2, 480x480 touch panel, 32 MB PSRAM), built with
ShapoGFX (no custom shaders). A Blender diorama (brick house, snowman,
illuminated tree) sits behind the screen plane; the IMU attitude
(complementary filter, after shapoco/xiamocon's imu_demo) moves the
virtual eye so tilting the board looks like looking around a real
diorama. Board layer and build configuration are carried over from
the Jolly demo / weather station, whose field logs proved them on the
real board; see those projects' AGENTS.md for the full story.

## Essentials (proven configuration)

- **ESP-IDF v5.5.7** (`~/esp/esp-idf-5.5.7`). 5.5.1 has no ESP32-P4
  rev3 support and produces an image the board refuses to boot.
  `CONFIG_ESP32P4_REV_MIN_300=y`; verify `REV_MIN_FULL=300` /
  `REV_MAX_FULL=399` in the generated sdkconfig and image headers.
- Partition table at 0x9000, factory app at 0x10000 (6 MB).
- Drawing worker stack is static internal SRAM; LP/RTC RAM is kept
  out of the heap; `SPIRAM_MALLOC_RESERVE_INTERNAL=32768` stays.
- M5GFX/M5Unified pinned 0.3.1; ShapoGFX v1.27.0 via `SHAPOGFX_PATH`.
- STRIP_ROWS = 40, strip buffers internal-first with PSRAM fallback,
  2D arenas in PSRAM, scene arenas 768 KB x2 in PSRAM (measured
  arena use ~387 KB at ~2,780 visible triangles, dropped 0).
- ShapoGFX options must agree between `m5corep4x/sdkconfig.defaults` and
  `host/CMakeLists.txt`: SHADER=0, CORRECT_PERSPECTIVE=1 (large
  textured ground/walls at a slant warp visibly with affine mapping),
  GOURAUD_STEP=4, VCACHE_SIZE=1024, COMPACT_RECORDS=0, DEPTH_BITS=16.
  Delete `sdkconfig` after changing the defaults.

## Layout

| Path | What |
|---|---|
| `app/christmas.cpp` | The application: attitude filter, off-axis projection, snow/lights/glow/smoke billboards, commands, perf log |
| `app/app.hpp` | Entry points; `Frame::imu` carries the IMU sample |
| `assets/make_diorama_blender.py` | Blender (bpy, headless) diorama -> `assets/out/`: `diorama.blend` + `diorama.glb` + `textures/*.png` |
| `make_models.sh` | Blender + gltf2cpp -> `app/model/diorama_model.hpp` |
| `m5corep4x/components/board/` | Panel, touch, **IMU** (`internal_imu = true`, `pollImu()`), frame loop |
| `host/` | PC preview; pose via `-x 'pose PITCH ROLL [YAW]'` |
| `m5corep4x/` | Board build (ESP-IDF project, `config.hpp`, `sdkconfig.defaults`); `main/` is the board entry, its `linker.lf` puts gfx3d + app text in IRAM |

## Coordinates and projection

- Diorama metres: X right, Y towards the top of the screen, Z out of
  the screen. Screen plane z = 0, x/y in [-5, 5] (screen width
  10 m); ground z = -1.5 extending to +/-11 m, darkening past the
  screen rectangle (vertex colours baked in Blender).
- Blender builds in the same frame (X right, Y back, Z up); glTF
  export is +Y up, so the app rotates the model +90 deg about X.
- Eye fixed in the world at (0, -11, 12.6) m in the reference pose
  (board flat, screen up); per frame `eyeLocal = q^-1 * eyeWorld`.
- Off-axis projection through the screen rectangle is folded into a
  shear in the model matrix (exact under the standard perspective
  camera at D = 12 m, half-angle atan(5/D)); derivation in
  `buildScene()`. ShapoGFX has no arbitrary-projection setter.
- Attitude: gyro integration + accelerometer tilt correction
  (tau 0.7 s), gyro bias learned while still, light display
  smoothing (tau 45 ms). IMU axes are M5Unified's converted frame
  (+X right, +Y top, +Z out); BMI270 and LSM6DS3TR-C boards both map
  to it. `imuflip x|y|z` is the escape hatch if a board disagrees.
  Yaw is unobservable (no magnetometer): tap resets the reference.
- `M5.Imu.update()` must be called before every `M5.Imu.getImuData()`
  (`pollImu()` does): getImuData() only converts the last sample read,
  and `M5.update()` does not read the IMU. Without it the values stay
  frozen at the first sample with no error (`valid 1`, accel ~1 g). Sign
  of it in the log: accel identical in every line.

## Model notes

- ~6,392 triangles total, joined by material into 16 meshes in
  Blender (`join_by_material()`); ~2,780 visible, dropped 0 in the
  host preview. Keep records well under the ~7.8k glitch ceiling
  seen in the Jolly demo.
- Textures are generated with numpy inside Blender (brick 256,
  others 128) and packed; `use_backface_culling = True` matters --
  without it every material exports double-sided and record count
  roughly doubles.
- The ground's material links vertex colour into Base Color, so its
  snow texture is not carried into glTF (mat0Vc has no texture);
  the baked light pool / edge fade is the ground's shading.
- Window positions are duplicated in `app/christmas.cpp` (`WINDOWS`)
  for snow lighting and glow; keep them in sync with the Blender
  script (house centre HX/HY, front wall y, attic window).
- Tree light spiral in the app must match the tree position/radii
  in the Blender script (centre (2.80, -1.45), tiers to z ~3.3).

## Loop

1. Edit `app/christmas.cpp`, or the model script and run
   `SHAPOGFX_PATH=... PYTHON=<venv python> ./make_models.sh`.
2. `./preview.sh -t 2.0 previews/front.png` and **open the PNG**.
   Tilts: `-x 'pose 0 25'`, `-x 'pose -20 0'`; snow animation:
   `-n 4 -i 0.45 -g 4`.
3. `m5corep4x/build.sh` (ESP-IDF v5.5.7, `SHAPOGFX_PATH` set); merge with
   esptool `merge_bin` at the partition offsets into `dist/`.
4. If no board is attached, say the firmware was built but not run.
   First field log should check: `board: IMU ...` type line, accel
   ~(0,0,1) flat / ~(0,1,0) upright, tilt direction of the parallax,
   `board: fps` and the `christmas: perf` split.
