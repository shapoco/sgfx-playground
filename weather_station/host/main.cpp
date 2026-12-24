// Preview on the PC: runs the application of ../app/ without a board and
// writes frames as PNG files, so that the picture can be checked (by a
// person or by a coding agent) before anything is flashed.
//
//   preview [options] [out.png]
//     -t SECONDS      time of the frame to write (default 1)
//     -n COUNT        write COUNT frames, out_000.png, out_001.png, ...
//     -i SECONDS      time between those frames (default 1)
//     -g COLUMNS      with -n: one picture of all the frames side by side in
//                     rows of COLUMNS (0: a single row). The way to look at
//                     motion in one still picture.
//     -a              with -n: one animated PNG (APNG) of the frames, played at
//                     the interval of -i. Browsers play it; most other
//                     viewers show its first frame.
//     -p X,Y          hold the pointer (touch) down at X,Y
//     -o X,Y          a mouse over X,Y with no button down (Pointer::hover)
//     -b BUTTONS      hold buttons down: letters of U D L R A B X Y, e.g. LA
//     -s ROWS         rows per strip (default app::STRIP_ROWS; 0: one strip)
//     -z WxH          the size of the screen (default: the board's)
//     -x LINE         a line for app::hooks.command, after setup(); may be
//                     given several times
//     -c DATETIME     the clock at time 0, as 2026-12-19T21:00 (default: the
//                     PC's local time); "unset" leaves the clock not set
//
// Options that feed the application sample data (what main/ gets from the
// network or sensors on the board) belong here too: add them next to -c and
// call the application's functions before the loop.
//
// The application is updated at 30 frames per second from time 0 to the
// frame written, then drawn in strips, as on the board.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#ifdef PREVIEW_ZLIB
#include <zlib.h>
#endif

#include "app.hpp"

namespace g2 = shapoco::gfx2d;

void *platform::alloc(size_t bytes, Memory) { return std::aligned_alloc(16, (bytes + 15) & ~(size_t)15); }

namespace {
bool clockSet = true;
std::time_t clockAtStart = std::time(nullptr);  // of time 0
float appTime = 0.0f;                           // the application's time now
}  // namespace

bool platform::localTime(std::tm &out) {
  const std::time_t now = clockAtStart + (std::time_t)appTime;
  localtime_r(&now, &out);
  return clockSet;
}

namespace {

int W = SCREEN_W, H = SCREEN_H;  // -z
constexpr float STEP = 1.0f / 30.0f;

uint32_t crc32(const uint8_t *p, size_t n, uint32_t crc) {
  static uint32_t table[256];
  if (!table[1]) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
  }
  crc = ~crc;
  for (size_t i = 0; i < n; i++) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void put32(std::vector<uint8_t> &v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back((uint8_t)(x >> s));
}

void chunk(std::FILE *f, const char *type, const std::vector<uint8_t> &data) {
  std::vector<uint8_t> v;
  put32(v, (uint32_t)data.size());
  v.insert(v.end(), type, type + 4);
  v.insert(v.end(), data.begin(), data.end());
  put32(v, crc32(v.data() + 4, v.size() - 4, 0));
  std::fwrite(v.data(), 1, v.size(), f);
}

// The pixels of a frame as the RGB rows of a PNG (each with its filter byte)
std::vector<uint8_t> rgbRows(const uint16_t *fb, int w, int h) {
  std::vector<uint8_t> raw;
  raw.reserve((size_t)(w * 3 + 1) * h);
  for (int y = 0; y < h; y++) {
    raw.push_back(0);  // filter: none
    for (int x = 0; x < w; x++) {
      const uint16_t s = fb[y * w + x];
      const uint16_t c = (uint16_t)((s >> 8) | (s << 8));  // RGB565_SWAPPED -> RGB565
      const int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
      raw.push_back((uint8_t)((r << 3) | (r >> 2)));
      raw.push_back((uint8_t)((g << 2) | (g >> 4)));
      raw.push_back((uint8_t)((b << 3) | (b >> 2)));
    }
  }
  return raw;
}

// A zlib stream of the rows: compressed when the build found zlib, stored
// blocks otherwise (larger files, no library needed)
std::vector<uint8_t> zlibStream(const std::vector<uint8_t> &raw) {
#ifdef PREVIEW_ZLIB
  {
    uLongf n = compressBound((uLong)raw.size());
    std::vector<uint8_t> packed(n);
    if (compress2(packed.data(), &n, raw.data(), (uLong)raw.size(), 6) == Z_OK) {
      packed.resize(n);
      return packed;
    }
  }
#endif
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  for (size_t off = 0; off < raw.size();) {
    const size_t n = std::min<size_t>(65535, raw.size() - off);
    z.push_back(off + n == raw.size() ? 1 : 0);
    z.push_back((uint8_t)n);
    z.push_back((uint8_t)(n >> 8));
    z.push_back((uint8_t)~n);
    z.push_back((uint8_t)(~n >> 8));
    z.insert(z.end(), raw.begin() + off, raw.begin() + off + n);
    off += n;
  }
  put32(z, (b << 16) | a);
  return z;
}

// An RGB PNG of w x h pixels. With several frames (each w x h) it is an
// animated PNG (APNG) that shows each for delayMs and loops; viewers that
// do not know APNG show the first frame.
bool writePng(const char *path, const std::vector<std::vector<uint16_t>> &frames, int w, int h,
              int delayMs) {
  std::FILE *f = std::fopen(path, "wb");
  if (!f) return false;
  static const uint8_t SIG[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::fwrite(SIG, 1, 8, f);
  std::vector<uint8_t> ihdr;
  put32(ihdr, (uint32_t)w);
  put32(ihdr, (uint32_t)h);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8 bits, RGB
  chunk(f, "IHDR", ihdr);
  const bool animated = frames.size() > 1;
  uint32_t seq = 0;
  if (animated) {
    std::vector<uint8_t> actl;
    put32(actl, (uint32_t)frames.size());
    put32(actl, 0);  // loop forever
    chunk(f, "acTL", actl);
  }
  for (size_t i = 0; i < frames.size(); i++) {
    if (animated) {
      std::vector<uint8_t> fctl;
      put32(fctl, seq++);
      put32(fctl, (uint32_t)w);
      put32(fctl, (uint32_t)h);
      put32(fctl, 0);
      put32(fctl, 0);
      fctl.push_back((uint8_t)(delayMs >> 8));
      fctl.push_back((uint8_t)delayMs);
      fctl.push_back((uint8_t)(1000 >> 8));
      fctl.push_back((uint8_t)(1000 & 255));
      fctl.push_back(0);  // dispose: none
      fctl.push_back(0);  // blend: source
      chunk(f, "fcTL", fctl);
    }
    std::vector<uint8_t> z = zlibStream(rgbRows(frames[i].data(), w, h));
    if (i == 0) {
      chunk(f, "IDAT", z);
    } else {
      std::vector<uint8_t> fdat;
      put32(fdat, seq++);
      fdat.insert(fdat.end(), z.begin(), z.end());
      chunk(f, "fdAT", fdat);
    }
  }
  chunk(f, "IEND", {});
  return std::fclose(f) == 0;
}

// The frames side by side in rows of `columns`, as one picture
std::vector<uint16_t> montage(const std::vector<std::vector<uint16_t>> &frames, int columns, int &w,
                              int &h) {
  const int rows = ((int)frames.size() + columns - 1) / columns;
  w = W * columns;
  h = H * rows;
  std::vector<uint16_t> sheet((size_t)w * h, 0);
  for (size_t i = 0; i < frames.size(); i++) {
    const int ox = (int)(i % columns) * W, oy = (int)(i / columns) * H;
    for (int y = 0; y < H; y++) {
      std::memcpy(&sheet[(size_t)(oy + y) * w + ox], &frames[i][(size_t)y * W], (size_t)W * 2);
    }
  }
  return sheet;
}

// The frame buffer and the drawing of a frame into it, as a board does it
std::vector<uint16_t> fb;
int stripRows = app::STRIP_ROWS;
g2::Graphics2D gfx[2];  // one 2D context per drawing core, as on the board

void drawStrip(g2::Graphics2D &g, const g2::Surface &target, int y, int core) {
  g.setTarget(target);
  g.resetTransform();
  g.translate(0.0f, (float)-y);
  app::draw(g, y, target.height, core);
}

// Stream rendering (app::hooks.beginStream): a queue of strips whose port
// copies each strip into the frame buffer
void drawStream() {
  constexpr int STRIPS = 4;
  static std::vector<uint16_t> pixels;
  static g2::StripQueue queue;
  static int rows = 0, width = 0;
  if (rows != stripRows || width != W) {
    rows = stripRows, width = W;
    pixels.assign((size_t)W * rows * STRIPS, 0);
    g2::StripQueue::Config cfg = {};
    cfg.format = g2::PixelFormat::RGB565_SWAPPED;
    cfg.width = (int16_t)W, cfg.rows = (int16_t)rows, cfg.strips = STRIPS;
    cfg.pixels = pixels.data();
    cfg.port.send = [](void *, const g2::Strip &strip) {
      std::memcpy(fb.data() + (size_t)strip.y * W + strip.x, strip.target.pixels, strip.bytes());
      queue.sent();
    };
    cfg.port.maxInFlight = STRIPS;
    queue.init(cfg);
  }
  queue.beginFrame(0, 0, (int16_t)W, (int16_t)H);
  if (app::hooks.beginStream(queue)) {
    for (int core = 0; core < app::DRAW_CORES; core++) app::hooks.drawStream(gfx[core], core);
  } else {
    // The application declined: the strips of the queue through draw()
    g2::Strip strip;
    for (int n = 0; queue.acquire(strip) == g2::StripStatus::ACQUIRED; n++) {
      drawStrip(gfx[(app::DRAW_CORES > 1) ? (n & 1) : 0], strip.target, strip.y, (app::DRAW_CORES > 1) ? (n & 1) : 0);
      queue.commit(strip);
    }
  }
  queue.flush();
}

void drawScreen() {
  if (app::hooks.beginStream && app::hooks.drawStream && stripRows <= 255) {
    drawStream();
    return;
  }
  int top = 0, bottom = H;
  if (app::hooks.frameRows) app::hooks.frameRows(top, bottom);
  if (top < 0) top = 0;
  if (bottom > H) bottom = H;
  int strip = 0;
  for (int y = top; y < bottom; y += stripRows, strip++) {
    const int rows = (bottom - y < stripRows) ? bottom - y : stripRows;
    const int core = (app::DRAW_CORES > 1) ? (strip & 1) : 0;
    drawStrip(gfx[core],
              {g2::PixelFormat::RGB565_SWAPPED, (int16_t)W, (int16_t)rows, (uint32_t)(W * 2),
               fb.data() + (size_t)y * W},
              y, core);
  }
}

}  // namespace

void platform::drawFrame() { drawScreen(); }


// Sample Fukuoka weather so the preview shows the full UI (the board
// gets the real thing from Open-Meteo in main/). -w CODE changes the
// current condition, --nodata shows the offline fallback.
bool sampleData = true;
int sampleCode = 1;
void feedSampleWeather() {
  if (!sampleData) return;
  app::Weather w;
  w.valid = true;
  w.temp = 12.4f; w.feels = 10.8f; w.humidity = 58.0f;
  w.windMs = 3.6f; w.windDir = 315.0f; w.precipMm = 0.0f;
  w.code = sampleCode; w.isDay = true; w.cloudCover = -1;
  w.sunriseHour = 7.2f; w.sunsetHour = 17.3f;
  std::snprintf(w.updated, sizeof(w.updated), "12/19 11:00");
  const int codes[6] = {1, 1, 2, 2, 3, 61};
  for (int i = 0; i < 6; i++) {
    w.hourly[i] = {12 + i * 2, 13.0f - i * 0.7f, codes[i], i * 12};
  }
  w.hourlyCount = 6;
  const int dcodes[5] = {1, 61, 3, 0, 2};
  for (int i = 0; i < 5; i++) {
    w.daily[i] = {12, 19 + i, (6 + i) % 7, dcodes[i], 14.0f - i, 6.0f - i, i * 15};
  }
  w.dailyCount = 5;
  app::setWeather(w);
  app::NetStatus n;
  n.state = 1;
  std::snprintf(n.detail, sizeof(n.detail), "192.168.1.42");
  app::setNetStatus(n);
}

int main(int argc, char **argv) {
  std::string out = "preview.png";
  float t = 1.0f, interval = 1.0f;
  int count = 1;
  std::vector<std::string> commands;
  int columns = -1;  // of -g; -1: separate files
  bool animate = false;
  app::Pointer pointer = {};
  uint16_t buttons = 0;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    const char *v = (i + 1 < argc) ? argv[i + 1] : "";
    if (!std::strcmp(a, "-t")) t = (float)std::atof(v), i++;
    else if (!std::strcmp(a, "-n")) count = std::atoi(v), i++;
    else if (!std::strcmp(a, "-i")) interval = (float)std::atof(v), i++;
    else if (!std::strcmp(a, "-s")) stripRows = std::atoi(v), i++;
    else if (!std::strcmp(a, "-x")) commands.push_back(v), i++;
    else if (!std::strcmp(a, "-w")) sampleCode = std::atoi(v), i++;
    else if (!std::strcmp(a, "--nodata")) sampleData = false;
    else if (!std::strcmp(a, "-z")) {
      if (std::sscanf(v, "%dx%d", &W, &H) != 2 || W < 16 || H < 16 || W > 4096 || H > 4096) {
        std::fprintf(stderr, "bad screen size: %s\n", v);
        return 1;
      }
      i++;
    }
    else if (!std::strcmp(a, "-g")) columns = std::atoi(v), i++;
    else if (!std::strcmp(a, "-a")) animate = true;
    else if (!std::strcmp(a, "-b")) {
      for (const char *c = v; *c; c++) {
        const char *at = std::strchr("UDLRABXY", *c);
        if (!at) {
          std::fprintf(stderr, "bad button: %c\n", *c);
          return 1;
        }
        buttons |= (uint16_t)(1u << (at - "UDLRABXY"));
      }
      i++;
    }
    else if (!std::strcmp(a, "-c")) {
      std::tm tm = {};
      if (!std::strcmp(v, "unset")) {
        clockSet = false;
      } else if (std::sscanf(v, "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour,
                             &tm.tm_min, &tm.tm_sec) >= 5) {
        tm.tm_year -= 1900;
        tm.tm_mon -= 1;
        tm.tm_isdst = -1;
        clockAtStart = std::mktime(&tm);
      } else {
        std::fprintf(stderr, "bad date and time: %s\n", v);
        return 1;
      }
      i++;
    }
    else if (!std::strcmp(a, "-p") || !std::strcmp(a, "-o")) {
      int x = 0, y = 0;
      if (std::sscanf(v, "%d,%d", &x, &y) != 2) {
        std::fprintf(stderr, "bad pointer position: %s\n", v);
        return 1;
      }
      const bool hover = a[1] == 'o';
      pointer = {!hover, (int16_t)x, (int16_t)y, hover};
      i++;
    } else if (a[0] == '-') {
      const bool help = !std::strcmp(a, "-h") || !std::strcmp(a, "--help");
      if (!help) std::fprintf(stderr, "unknown option: %s\n", a);
      std::fprintf(help ? stdout : stderr,
                   "usage: preview [-t SECONDS] [-n COUNT] [-i SECONDS] [-p X,Y] [-b BUTTONS] [-s ROWS]\n"
                   "               [-o X,Y] [-z WxH] [-x LINE]...\n"
                   "               [-c YYYY-MM-DDTHH:MM | -c unset] [-g COLUMNS | -a] [out.png]\n");
      return help ? 0 : 1;
    } else {
      out = a;
    }
  }
  if (stripRows <= 0 || stripRows > H) stripRows = H;

  if (count < 1) count = 1;
  const bool together = count > 1 && (animate || columns >= 0);
  std::vector<std::vector<uint16_t>> kept;  // the frames of -g / -a
  fb.assign((size_t)W * H, 0);
  for (g2::Graphics2D &g : gfx) {
    const size_t bytes = g2::Graphics2D::arenaBytes(16384);
    g.init(platform::alloc(bytes, platform::Memory::FAST), bytes);
  }

  app::setup(W, H);
  feedSampleWeather();
  for (const std::string &line : commands) {
    if (app::hooks.command) app::hooks.command(line.c_str());
    else std::fprintf(stderr, "-x %s: the application takes no commands\n", line.c_str());
  }
  float now = 0.0f, prev = 0.0f;
  bool first = true;
  for (int n = 0; n < count; n++) {
    const float target = t + interval * (float)n;
    // Advance to the frame, then draw it
    const int steps = (int)((target - now) / STEP + 0.999f);
    const float t0 = now;
    for (int k = first ? 0 : 1; k <= steps; k++) {
      now = (steps > 0) ? t0 + (target - t0) * (float)k / (float)steps : target;
      appTime = now;
      app::Frame frame = {now, first ? 0.0f : now - prev, pointer, buttons};
      app::update(frame);
      if (app::hooks.present) app::hooks.present();
      first = false;
      prev = now;
    }
    drawScreen();
    if (together) {
      kept.push_back(fb);
      continue;
    }
    std::string path = out;
    if (count > 1) {
      char suffix[16];
      std::snprintf(suffix, sizeof(suffix), "_%03d", n);
      const size_t dot = path.rfind('.');
      path.insert(dot == std::string::npos ? path.size() : dot, suffix);
    }
    if (!writePng(path.c_str(), {fb}, W, H, 0)) {
      std::fprintf(stderr, "cannot write %s\n", path.c_str());
      return 1;
    }
    std::printf("%s: %dx%d, t = %.2f s\n", path.c_str(), W, H, (double)target);
  }
  if (together) {
    bool ok;
    int w = W, h = H;
    if (animate) {
      int delayMs = (int)(interval * 1000.0f + 0.5f);
      if (delayMs < 10) delayMs = 10;
      if (delayMs > 60000) delayMs = 60000;
      ok = writePng(out.c_str(), kept, W, H, delayMs);
    } else {
      const std::vector<uint16_t> sheet = montage(kept, columns > 0 ? columns : count, w, h);
      ok = writePng(out.c_str(), {sheet}, w, h, 0);
    }
    if (!ok) {
      std::fprintf(stderr, "cannot write %s\n", out.c_str());
      return 1;
    }
    std::printf("%s: %dx%d, %d frames from t = %.2f s, %.2f s apart%s\n", out.c_str(), w, h, count,
                (double)t, (double)interval, animate ? " (animated)" : "");
  }
  return 0;
}
