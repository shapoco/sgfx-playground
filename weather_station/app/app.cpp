// Fukuoka weather station for the M5Stack CoreP4X (480x480).
//
// Background: real-time 3D meadow (scene.cpp, shapoco::gfx3d) at grass
// height, following the weather and the time of day.
// Foreground: Fukuoka City current conditions + hourly/daily forecasts
// in white text with a black outline (shapoco::gfx2d), vector icons.
//
// Two FrameScenes alternate: update() builds the next frame while the
// previous one is still being drawn on the other core
// (app::hooks.present), then both cores draw strips of it.
//
// Touch: tap cycles the overlay (full -> minimal -> scene only).
// Serial commands (also -x in the preview): weather clear|cloud|rain|
// snow|fog|thunder|auto, time HH:MM|auto, blades N|auto, ui 0|1|2, stats.

#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "model/font_jp.hpp"
#include "scene.hpp"
#include "shapoco/gfx2d/fonts.hpp"

namespace app {

namespace g2 = shapoco::gfx2d;

namespace {

int screenW = 480, screenH = 480;
scene::FrameScene scenes[2];
int frontIdx = 0;   // presented, drawn by draw()
int backIdx = 1;    // built by update()
bool haveFront = false;

Weather weather;        // latest from the network task (guarded by copy)
NetStatus netStatus;
volatile bool weatherDirty = false;
volatile bool netDirty = false;

int codeOverride = -1;
float hourOverride = -1.0f;
int uiMode = 0;  // 0 full, 1 minimal, 2 hidden
float fpsEma = 0.0f;
float nextStatsAt = 5.0f;
bool pointerWasDown = false;
float flash = 0.0f;
float nextFlashAt = 6.0f;
uint32_t flashRng = 12345u;

const char *weekdayJp(int wd) {
  static const char *names[] = {"日", "月", "火", "水", "木", "金", "土"};
  return names[((wd % 7) + 7) % 7];
}

const char *conditionJp(int code) {
  if (code == 0) return "快晴";
  if (code == 1) return "晴れ";
  if (code == 2) return "晴れ時々曇り";
  if (code == 3) return "曇り";
  if (code == 45 || code == 48) return "霧";
  if (code >= 51 && code <= 57) return "霧雨";
  if (code == 61 || code == 80) return "小雨";
  if (code == 63 || code == 81) return "雨";
  if (code == 65 || code == 82) return "強い雨";
  if (code == 66 || code == 67) return "着氷性の雨";
  if (code == 71 || code == 85) return "小雪";
  if (code == 73 || code == 86) return "雪";
  if (code == 75) return "大雪";
  if (code == 77) return "霧雪";
  if (code >= 95) return "雷雨";
  return "不明";
}

const char *windDirJp(float deg) {
  static const char *names[] = {"北", "北東", "東", "南東",
                                "南", "南西", "西", "北西"};
  int i = (int)std::lround(deg / 45.0f) & 7;
  return names[i];
}

enum class Icon { Sun, Moon, SunCloud, Cloud, Rain, Snow, Fog, Thunder };
Icon iconFor(int code, bool isDay) {
  if (code == 0 || code == 1) return isDay ? Icon::Sun : Icon::Moon;
  if (code == 2) return isDay ? Icon::SunCloud : Icon::Cloud;
  if (code == 3) return Icon::Cloud;
  if (code == 45 || code == 48) return Icon::Fog;
  if (code >= 95) return Icon::Thunder;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Icon::Snow;
  return Icon::Rain;
}

// Vector weather icon centered at (cx, cy) with radius r. Shapes are
// drawn black and slightly larger first, giving a black outline like
// the text.
void drawIcon(g2::Graphics2D &g, Icon icon, int cx, int cy, int r, float t) {
  const g2::Color black = g2::Colors::BLACK;
  const g2::Color sunC = g2::makeColor(255, 205, 40);
  const g2::Color cloudC = g2::makeColor(245, 248, 252);
  const g2::Color cloudDark = g2::makeColor(175, 188, 205);
  const g2::Color rainC = g2::makeColor(90, 170, 255);
  const g2::Color snowC = g2::Colors::WHITE;
  auto disc = [&](int x, int y, int rad, g2::Color c) {
    g.fillCircle(x, y, rad + 2, black);
    g.fillCircle(x, y, rad, c);
  };
  auto cloud = [&](int x, int y, int s, g2::Color c) {
    // Union of discs + base bar, black pass first (offset by outline).
    for (int pass = 0; pass < 2; pass++) {
      const int o = pass == 0 ? 2 : 0;
      const g2::Color col = pass == 0 ? black : c;
      g.fillCircle(x - s * 55 / 100, y + s * 12 / 100, s * 42 / 100 + o, col);
      g.fillCircle(x, y - s * 22 / 100, s * 55 / 100 + o, col);
      g.fillCircle(x + s * 58 / 100, y + s * 10 / 100, s * 44 / 100 + o, col);
      g.fillRect(x - s * 92 / 100 - o, y + s * 8 / 100,
                 s * 188 / 100 + 2 * o, s * 46 / 100 + o, col);
    }
  };
  auto sun = [&](int x, int y, int s) {
    for (int i = 0; i < 8; i++) {
      const float a = i * 3.14159265f / 4.0f + t * 0.05f;
      const int x0 = x + (int)(std::cos(a) * s * 0.78f);
      const int y0 = y + (int)(std::sin(a) * s * 0.78f);
      const int x1 = x + (int)(std::cos(a) * s * 1.12f);
      const int y1 = y + (int)(std::sin(a) * s * 1.12f);
      g.drawLine(x0, y0, x1, y1, black);
      g.drawLine(x0, y0 + 1, x1, y1 + 1, black);
      g.drawLine(x0 + 1, y0, x1 + 1, y1, sunC);
    }
    disc(x, y, s * 58 / 100, sunC);
  };
  switch (icon) {
    case Icon::Sun:
      sun(cx, cy, r);
      break;
    case Icon::Moon: {
      disc(cx, cy, r * 72 / 100, g2::makeColor(240, 244, 255));
      // Bite out of the moon with a translucent dark disc is not possible
      // over a photo-like background; draw a crescent with two arcs'
      // worth of offset disc in sky-neutral dark blue-black outline
      // color only when small... Instead: full moon with craters.
      g.fillCircle(cx - r / 4, cy - r / 6, std::max(2, r / 7),
                   g2::makeColor(205, 212, 228));
      g.fillCircle(cx + r / 5, cy + r / 4, std::max(2, r / 9),
                   g2::makeColor(205, 212, 228));
      break;
    }
    case Icon::SunCloud:
      sun(cx - r * 38 / 100, cy - r * 42 / 100, r * 62 / 100);
      cloud(cx + r * 12 / 100, cy + r * 30 / 100, r * 78 / 100, cloudC);
      break;
    case Icon::Cloud:
      cloud(cx, cy, r, cloudC);
      break;
    case Icon::Rain:
    case Icon::Thunder:
    case Icon::Snow: {
      cloud(cx, cy - r * 28 / 100, r * 88 / 100,
            icon == Icon::Rain ? cloudDark : cloudC);
      const int y0 = cy + r * 38 / 100;
      if (icon == Icon::Rain) {
        for (int i = -1; i <= 1; i++) {
          const int x = cx + i * r * 45 / 100;
          const int drop = (int)(std::fmod(t * 26.0f + i * 7.0f, 10.0f));
          g.drawLine(x, y0 + drop / 2, x - r / 8, y0 + r * 42 / 100 + drop / 2, black);
          g.drawLine(x + 1, y0 + drop / 2, x - r / 8 + 1,
                     y0 + r * 42 / 100 + drop / 2, rainC);
        }
      } else if (icon == Icon::Snow) {
        for (int i = -1; i <= 1; i++) {
          const int x = cx + i * r * 48 / 100;
          const int y = y0 + r * 22 / 100 + (int)(std::fmod(t * 9.0f + i * 5.0f, 8.0f));
          const int s = std::max(3, r / 5);
          g.drawLine(x - s, y, x + s, y, black);
          g.drawLine(x, y - s, x, y + s, black);
          g.drawLine(x - s + 1, y, x + s + 1, y, snowC);
          g.drawLine(x + 1, y - s, x + 1, y + s, snowC);
        }
      } else {
        // Lightning bolt polygon.
        const int bx = cx, by = cy + r * 18 / 100;
        const g2::vec2i bolt[] = {
            {bx + r / 6, by}, {bx - r / 4, by + r * 55 / 100},
            {bx - r / 16, by + r * 55 / 100}, {bx - r / 5, by + r},
            {bx + r * 38 / 100, by + r * 38 / 100}, {bx + r / 10, by + r * 38 / 100}};
        g.fillPolygon(bolt, 6, black);
        g2::vec2i inner[6];
        for (int i = 0; i < 6; i++) inner[i] = {bolt[i].x, bolt[i].y - 2};
        g.fillPolygon(inner, 6, g2::makeColor(255, 220, 60));
      }
      break;
    }
    case Icon::Fog: {
      cloud(cx, cy - r * 30 / 100, r * 85 / 100, cloudDark);
      for (int i = 0; i < 3; i++) {
        const int y = cy + r * (28 + i * 26) / 100;
        const int w = r * (150 - i * 22) / 100;
        g.fillRoundRect(cx - w / 2 - 2, y - 3, w + 4, 7, 3, black);
        g.fillRoundRect(cx - w / 2, y - 2, w, 5, 2, cloudC);
      }
      break;
    }
  }
}

void text(g2::Graphics2D &g, g2::Font font, int x, int y, const char *s,
          int outline = 2, g2::TextAlign align = g2::TextAlign::LEFT) {
  g.setFont(font);
  g.setTextColor(g2::Colors::WHITE);
  g.setTextOutline(g2::Colors::BLACK, outline);
  g.setTextAlign(align);
  g.drawString(x, y, s);
}

void drawUi(g2::Graphics2D &g, const scene::FrameScene &fs) {
  if (uiMode == 2) return;
  const Weather &w = fs.weather;
  const float t = fs.time;
  char buf[128];

  // --- top left: place, date, current conditions
  text(g, &fonts::Jp28, 18, 12, "福岡市", 2);
  std::tm tm;
  const bool clockSet = platform::localTime(tm);
  if (clockSet) {
    std::snprintf(buf, sizeof(buf), "%d月%d日(%s)", tm.tm_mon + 1, tm.tm_mday,
                  weekdayJp(tm.tm_wday));
    text(g, &fonts::Jp20, 118, 20, buf, 2);
    std::snprintf(buf, sizeof(buf), "%d:%02d", tm.tm_hour, tm.tm_min);
    text(g, &fonts::Jp28, screenW - 18, 12, buf, 2, g2::TextAlign::RIGHT);
  }
  // Network / update status, top right under the clock.
  {
    const char *label = "";
    switch (fs.net.state) {
      case 1: label = "有線LAN"; break;
      case 2: label = "Wi-Fi"; break;
      case 3: label = "Wi-Fi設定中"; break;
      case 4: label = "接続中"; break;
      default: label = "未接続"; break;
    }
    std::snprintf(buf, sizeof(buf), "%s %s", label, fs.net.detail);
    text(g, &fonts::Jp16, screenW - 18, 50, buf, 1, g2::TextAlign::RIGHT);
    if (w.valid && w.updated[0]) {
      std::snprintf(buf, sizeof(buf), "更新 %s", w.updated);
      text(g, &fonts::Jp16, screenW - 18, 72, buf, 1, g2::TextAlign::RIGHT);
    }
  }

  const int code = fs.env.code;
  const bool isDay = fs.env.day > 0.35f;
  drawIcon(g, iconFor(code, isDay), 62, 122, 36, t);
  if (w.valid) {
    std::snprintf(buf, sizeof(buf), "%.1f°", (double)w.temp);
    text(g, &fonts::Big64, 112, 76, buf, 3);
    text(g, &fonts::Jp28, 112 + g.textMetrics(buf).width + 2, 104, "C", 2);
    text(g, &fonts::Jp24, 22, 168, conditionJp(code), 2);
    std::snprintf(buf, sizeof(buf), "体感 %.0f°  湿度 %.0f%%", (double)w.feels,
                  (double)w.humidity);
    text(g, &fonts::Jp20, 22, 202, buf, 2);
    std::snprintf(buf, sizeof(buf), "風 %s %.1fm/s  降水 %.1fmm",
                  windDirJp(w.windDir), (double)w.windMs, (double)w.precipMm);
    text(g, &fonts::Jp20, 22, 230, buf, 2);
  } else {
    text(g, &fonts::Big64, 112, 76, "--.-°", 3);
    text(g, &fonts::Jp24, 18, 168, "天気データ取得中", 2);
    if (fs.net.state == 3) {
      text(g, &fonts::Jp20, 18, 202, "スマホで上のWi-Fiに接続して設定", 2);
    } else if (fs.net.state == 0) {
      text(g, &fonts::Jp20, 18, 202, "有線LANを接続してください", 2);
      text(g, &fonts::Jp20, 18, 230, "(Wi-FiはC6モジュール装着時)", 2);
    }
  }

  if (uiMode == 1) return;

  // --- bottom forecast panel
  // Panel sits high enough to leave a strip below it for the attribution.
  const int panelY = screenH - 178;
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRoundRect(10, panelY, screenW - 20, 154, 16,
                  g2::makeColor(8, 18, 28, 105));
  g.drawRoundRect(10, panelY, screenW - 20, 154, 16,
                  g2::makeColor(255, 255, 255, 70));

  if (w.valid && w.hourlyCount > 0) {
    const int cols = w.hourlyCount;
    const int colW = (screenW - 40) / cols;
    for (int i = 0; i < cols; i++) {
      const HourlyForecast &h = w.hourly[i];
      const int cx = 20 + colW * i + colW / 2;
      std::snprintf(buf, sizeof(buf), "%d時", h.hour);
      text(g, &fonts::Jp16, cx, panelY + 8, buf, 1, g2::TextAlign::CENTER);
      drawIcon(g, iconFor(h.code, h.hour >= 6 && h.hour < 18), cx,
               panelY + 46, 15, t);
      std::snprintf(buf, sizeof(buf), "%.0f°", (double)h.temp);
      text(g, &fonts::Jp20, cx, panelY + 60, buf, 1, g2::TextAlign::CENTER);
      if (h.precipProb >= 0) {
        std::snprintf(buf, sizeof(buf), "%d%%", h.precipProb);
        g.setFont(&fonts::Jp16);
        g.setTextColor(g2::makeColor(150, 205, 255));
        g.setTextOutline(g2::Colors::BLACK, 1);
        g.setTextAlign(g2::TextAlign::CENTER);
        g.drawString(cx, panelY + 82, buf);
      }
    }
  }
  // Divider + daily row
  g.fillRect(22, panelY + 104, screenW - 44, 1, g2::makeColor(255, 255, 255, 80));
  if (w.valid && w.dailyCount > 0) {
    const int cols = w.dailyCount;
    const int colW = (screenW - 40) / cols;
    for (int i = 0; i < cols; i++) {
      const DailyForecast &d = w.daily[i];
      const int cx = 20 + colW * i + colW / 2;
      std::snprintf(buf, sizeof(buf), "%s %d/%d", weekdayJp(d.weekday),
                    d.month, d.day);
      text(g, &fonts::Jp16, cx, panelY + 110, buf, 1, g2::TextAlign::CENTER);
      drawIcon(g, iconFor(d.code, true), cx - colW / 4, panelY + 138, 11, t);
      std::snprintf(buf, sizeof(buf), "%.0f/%.0f°", (double)d.hi, (double)d.lo);
      text(g, &fonts::Jp16, cx + colW / 5, panelY + 130, buf, 1,
           g2::TextAlign::CENTER);
    }
  } else {
    text(g, &fonts::Jp20, screenW / 2, panelY + 52, "予報データなし", 1,
         g2::TextAlign::CENTER);
  }
  // Attribution (Open-Meteo / CC BY 4.0)
  text(g, &fonts::Jp16, 16, screenH - 20, "Open-Meteo", 1);
}

void onCommand(const char *line) {
  char arg[64] = "";
  char cmd[32] = "";
  std::sscanf(line, "%31s %63s", cmd, arg);
  if (!std::strcmp(cmd, "weather")) {
    if (!std::strcmp(arg, "clear")) codeOverride = 0;
    else if (!std::strcmp(arg, "cloud")) codeOverride = 3;
    else if (!std::strcmp(arg, "rain")) codeOverride = 63;
    else if (!std::strcmp(arg, "snow")) codeOverride = 73;
    else if (!std::strcmp(arg, "fog")) codeOverride = 45;
    else if (!std::strcmp(arg, "thunder")) codeOverride = 95;
    else if (!std::strcmp(arg, "auto")) codeOverride = -1;
    std::printf("weather override: %d\n", codeOverride);
  } else if (!std::strcmp(cmd, "time")) {
    if (!std::strcmp(arg, "auto")) hourOverride = -1.0f;
    else {
      int hh = 0, mm = 0;
      if (std::sscanf(arg, "%d:%d", &hh, &mm) >= 1)
        hourOverride = hh + mm / 60.0f;
    }
    std::printf("time override: %.2f\n", (double)hourOverride);
  } else if (!std::strcmp(cmd, "blades")) {
    if (!std::strcmp(arg, "auto")) scene::setBladeBudget(0);
    else scene::setBladeBudget(std::atoi(arg));
    std::printf("blade budget: %d\n", scene::bladeBudget());
  } else if (!std::strcmp(cmd, "ui")) {
    uiMode = std::atoi(arg) % 3;
  } else if (!std::strcmp(cmd, "stats")) {
    scene::logStats(scenes[frontIdx], fpsEma);
  } else {
    std::printf("commands: weather clear|cloud|rain|snow|fog|thunder|auto, "
                "time HH:MM|auto, blades N|auto, ui 0|1|2, stats\n");
  }
}

void onPresent() {
  // The back scene just built becomes the front; the old front is free
  // to be rebuilt by the next update().
  if (haveFront) scenes[frontIdx].g3d.endRender();
  const int tmp = frontIdx;
  frontIdx = backIdx;
  backIdx = tmp;
  haveFront = true;
}

}  // namespace

void setWeather(const Weather &w) {
  weather = w;
  weatherDirty = true;
}
void setNetStatus(const NetStatus &n) {
  netStatus = n;
  netDirty = true;
}

void setup(int width, int height) {
  screenW = width;
  screenH = height;
  scene::init(width, height);
  hooks.command = onCommand;
  hooks.present = onPresent;
  std::printf("Fukuoka weather station: %dx%d, tap cycles overlay\n", width,
              height);
}

void update(const Frame &frame) {
  if (frame.dt > 0.0001f) {
    const float fps = 1.0f / frame.dt;
    fpsEma = (fpsEma <= 0) ? fps : fpsEma + (fps - fpsEma) * 0.06f;
  }
  // Touch tap: cycle overlay mode.
  if (frame.pointer.down && !pointerWasDown) uiMode = (uiMode + 1) % 3;
  pointerWasDown = frame.pointer.down;

  std::tm tm;
  const bool clockSet = platform::localTime(tm);
  float hour = 11.0f;
  if (clockSet) hour = tm.tm_hour + tm.tm_min / 60.0f + tm.tm_sec / 3600.0f;
  if (hourOverride >= 0) hour = hourOverride;

  // Lightning flashes while thundering.
  scene::FrameScene &fs = scenes[backIdx];
  fs.weather = weather;
  fs.net = netStatus;
  weatherDirty = false;
  netDirty = false;
  {
    // Peek at the effective code to schedule flashes.
    const int code = codeOverride >= 0 ? codeOverride
                                       : (weather.valid ? weather.code : 1);
    if (code >= 95 && frame.time >= nextFlashAt) {
      flashRng = flashRng * 1664525u + 1013904223u;
      nextFlashAt = frame.time + 2.5f + (flashRng >> 24) / 255.0f * 6.0f;
      flash = 1.0f;
    }
  }
  flash = std::fmax(0.0f, flash - frame.dt * 5.0f);
  fs.env = scene::makeEnv(hour, clockSet, weather, codeOverride, flash);
  scene::build(fs, frame.time, frame.dt);

  if (frame.time >= nextStatsAt) {
    nextStatsAt = frame.time + 5.0f;
    scene::logStats(scenes[frontIdx], fpsEma);
  }
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  const scene::FrameScene &fs = scenes[frontIdx];
  if (!haveFront || !fs.built) {
    g.clear(g2::makeColor(30, 90, 40));
    return;
  }
  scene::render(const_cast<scene::FrameScene &>(fs), g, y, rows, core, screenW);
  drawUi(g, fs);
  g.clearTextEffects();
  g.setTextAlign(g2::TextAlign::LEFT);
}

}  // namespace app
