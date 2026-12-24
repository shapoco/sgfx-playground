#include "show.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "assets.hpp"
#include "blur.hpp"

namespace show {
namespace {
using g3::mat4f;
constexpr float PI = 3.14159265f, TAU = 2 * PI;
constexpr float Z_NEAR = 0.3f, Z_FAR = 900.0f;
constexpr float RING = 4.1f;                 // the horses' circle
constexpr float PANORAMA_TAN = 0.785f;       // the strip's top edge
constexpr int MAP_W = 256, MAP_H = 160;
constexpr float DEPTH_SCALE = 512.0f;
constexpr int HERO = 9;                       // a level of detail beyond the nearest
int coatOf(int i) { return (i * 5 + i / 4) % 4; }
constexpr int DOF_SIZE = 2;                  // (4 rows of margin: drawBlurred() counts on it)
constexpr float ALIVE = 46.5f;               // the horses wake
constexpr float ASCENT = 63.0f;              // and take off

float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
float smooth(float a, float b, float x) { x = clamp01((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float mix(float a, float b, float k) { return a + (b - a) * k; }
vec3f polar(float r, float a, float y) { return {r * std::cos(a), y, r * std::sin(a)}; }
g2::Color rgb(const vec3f &c) {
  auto f = [](float v) { return (int)(clamp01(v) * 255.0f); };
  return g2::makeColor(f(c.x), f(c.y), f(c.z));
}
vec3f mul(const vec3f &a, const vec3f &b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

g3::Material unlit(const g2::Texture *tex, g3::BlendMode blend, uint32_t flags) {
  return {{1, 1, 1, 1}, {1, 1, 1, 1}, tex, blend, 0, 0, 0, flags | (tex ? g3::MaterialFlags::TEXTURE : 0)};
}
bool expand(const g2::CompressedTexture *src, g2::Texture &out) {
  void *p = platform::alloc(src->pixelBytes(), platform::Memory::LARGE);
  return p && g2::decompress(*src, p, src->pixelBytes(), out);
}

// Half the size, for what is seen from afar: fewer texels to fetch, and no shimmer
bool halve(const g2::Texture &in, g2::Texture &out) {
  const int w = in.width / 2, h = in.height / 2;
  uint16_t *p = (uint16_t *)platform::alloc((size_t)w * h * 2, platform::Memory::LARGE);
  if (!p) return false;
  for (int y = 0; y < h; y++) {
    const uint16_t *a = (const uint16_t *)in.linePtr(y * 2), *b = (const uint16_t *)in.linePtr(y * 2 + 1);
    for (int x = 0; x < w; x++) {
      uint32_t r = 2, g = 2, bl = 2;
      for (uint16_t v : {a[x * 2], a[x * 2 + 1], b[x * 2], b[x * 2 + 1]}) {
        const uint32_t c = g2::bswap16(v);
        r += c >> 11, g += (c >> 5) & 63, bl += c & 31;
      }
      p[y * w + x] = g2::bswap16((uint16_t)((r >> 2) << 11 | (g >> 2) << 5 | bl >> 2));
    }
  }
  out = g2::makeTexture(g2::PixelFormat::RGB565_SWAPPED, w, h, p);
  return true;
}
float fraction(float x) { x -= (float)(int)x; return x < 0 ? x + 1 : x; }

// Where the middle of the herd is on its way around, once it is together (place())
float herdAt(float t) { return 0.4f * (t - 14) + 0.2f * (t - 50.97f) + 0.625f; }
constexpr float PASS = 85.3f;                 // it crosses in front of the camera
const float FINALE_AZ = herdAt(PASS);

// The fireworks: when they burst, where (across, from the axis of the carousel, up), how
enum Kind { BALL, WILLOW, RINGED };
constexpr float GIANT = 86.7f;               // the last and largest, and with it the name
struct Fire { float at, across, r, y; int kind; float power; uint32_t color; };
const Fire FIRES[] = {
    {76.9f, -.34f, 26, 14, BALL, 1.05f, 0xFF4830},   {77.8f, .30f, 30, 17, RINGED, 1.20f, 0x40A0FF},
    {78.7f, -.10f, 34, 18, WILLOW, 1.35f, 0xFFB040}, {79.5f, .50f, 28, 13, BALL, 0.95f, 0xFF50A0},
    {80.1f, -.52f, 30, 16, RINGED, 1.20f, 0xB058FF}, {80.9f, .16f, 36, 19, BALL, 1.30f, 0x40E888},
    {81.8f, -.30f, 28, 14, BALL, 1.00f, 0x40A0FF},   {82.5f, .42f, 32, 17, WILLOW, 1.35f, 0xFFB040},
    {83.3f, -.06f, 36, 18, RINGED, 1.30f, 0xFF4830}, {84.1f, -.50f, 28, 13, BALL, 1.00f, 0x40E888},
    {84.7f, .30f, 30, 16, BALL, 1.15f, 0xB058FF},    {85.4f, -.24f, 34, 18, RINGED, 1.25f, 0xFF50A0},
    {GIANT, .0f, 40, 25, WILLOW, 2.60f, 0xFFB848},   {87.7f, .52f, 30, 12, BALL, 0.95f, 0x40A0FF},
    {88.2f, -.54f, 30, 12, BALL, 0.95f, 0xFF4830},   {89.2f, .02f, 42, 22, WILLOW, 1.95f, 0xFFB848},
    {90.0f, -.60f, 32, 14, RINGED, 1.10f, 0x40A0FF},
};
constexpr int FIRE_COUNT = sizeof(FIRES) / sizeof(FIRES[0]);
constexpr float RISE = 1.25f;                 // seconds from the ice to the burst

struct Shot { float at; const char *title, *note; };
const Shot SHOTS[] = {
    {0.0f, "", ""},
    {13.0f, "Mirror of Ice", "a span shader over a mirrored scene"},
    {24.0f, "Depth of Field", "blurred by the depth of every pixel"},
    {35.0f, "Baked Light", "144 bulbs, path traced in Blender"},
    {46.0f, "Skinned Horses", "24 bones each, two motions mixed"},
    {54.5f, "Shadow Map", "cast from the heart of the carousel"},
    {64.0f, "Two Cores", "one builds while the other draws"},
    {76.0f, "", ""},
};
constexpr int SHOT_COUNT = sizeof(SHOTS) / sizeof(SHOTS[0]);
const uint32_t FIRE_COLORS[] = {0xFFB040, 0xFF5038, 0x60B8FF, 0xFFE0A0, 0xC070FF, 0x58F0A0, 0xFF70A8, 0xF0F4FF};
}  // namespace

namespace {
uint32_t nowUs() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace
void Show::lap(Stage s) {
  const uint32_t t = nowUs();
  stageUs_[s] += t - mark_;
  mark_ = t;
}

bool Show::init(int width, int height) {
  using platform::Memory;
  w_ = width, h_ = height;
  auto large = [](size_t n) { return platform::alloc(n, Memory::LARGE); };
  // Small, busy buffers first: they get what internal RAM is left
  const g3::DepthOfField probe = [] { g3::DepthOfField d; d.size = DOF_SIZE; return d; }();
  for (int c = 0; c < app::DRAW_CORES; c++) {
    dofWork_[c] = platform::alloc(blur::workBytes(w_, app::STRIP_ROWS), Memory::FAST);
    depth_[c] = (uint16_t *)platform::alloc((size_t)w_ * app::STRIP_ROWS * 2, Memory::FAST);
    margins_[c] = (uint16_t *)large((size_t)w_ * 2 * probe.margin() * 2);
    if (!dofWork_[c] || !depth_[c] || !margins_[c]) return false;
  }
  for (uint16_t *&e : edges_) {
    e = (uint16_t *)large((size_t)w_ * EDGE_ROWS * ((h_ + app::STRIP_ROWS - 1) / app::STRIP_ROWS) * 2);
    if (!e) return false;
  }
  for (Scene &s : scene_) {
    void *arena = large(app::ARENA_BYTES);
    s.map.pixels = (uint16_t *)large(MAP_W * MAP_H * 2);
    s.map.width = MAP_W, s.map.height = MAP_H;
    s.map.tiles = (uint16_t *)large(s.map.tileBytes());
    if (!arena || !s.map.pixels || !s.map.tiles) return false;
    g3::Config cfg = g3::defaultConfig((int16_t)w_, (int16_t)h_, arena, app::ARENA_BYTES);
    cfg.renderContexts = app::DRAW_CORES;
    cfg.spanCapacity = 420;
    s.g3d.init(cfg);
    s.dof.size = DOF_SIZE;
    s.dof.scale = DEPTH_SCALE;
    s.iceShader.vertex = nullptr;
    s.iceShader.span = ice::span;
    s.iceShader.user = &s.ice;
    s.iceMat = unlit(nullptr, g3::BlendMode::ALPHA, g3::MaterialFlags::DOUBLE_SIDED);
    s.iceMat.shader = &s.iceShader;
  }
  if (!expand(assets::panorama, nightSky_) || !expand(assets::panorama, panorama_[0]) || !halve(panorama_[0], panorama_[1]) || !expand(assets::envmap, envmap_) ||
      !expand(assets::carouselTex, carouselTex_[0]) || !expand(assets::aurora, aurora_)) return false;
  for (int i = 1; i < 4; i++) if (!halve(carouselTex_[i - 1], carouselTex_[i])) return false;
  // The snow on the ice and its halvings, each in tiles of 8 x 8
  {
    const uint16_t *from = assets::iceMap;
    for (int i = 0, n = 512; i < ice::MIPS; i++, n /= 2) {
      const size_t bytes = (size_t)n * n * 2;
      uint16_t *tiled = (uint16_t *)platform::alloc(bytes, n <= 128 ? Memory::FAST : Memory::LARGE);
      uint16_t *half = i + 1 < ice::MIPS ? (uint16_t *)large(bytes / 4) : nullptr;
      if (!tiled || (i + 1 < ice::MIPS && !half)) return false;
      for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) tiled[(size_t)(y >> 3) * n * 8 + (x >> 3) * 64 + (y & 7) * 8 + (x & 7)] = from[(size_t)y * n + x];
      }
      if (half) for (int y = 0; y < n / 2; y++) {
        for (int x = 0; x < n / 2; x++) {
          uint32_t hi = 2, lo = 2;
          for (int k = 0; k < 4; k++) {
            const uint16_t v = from[(size_t)(y * 2 + (k >> 1)) * n + x * 2 + (k & 1)];
            hi += v >> 8, lo += v & 255;
          }
          half[y * (n / 2) + x] = (uint16_t)((hi >> 2) << 8 | lo >> 2);
        }
      }
      iceMaps_[i] = tiled, from = half;
    }
  }
  for (int l = 0; l < assets::LODS; l++) {
    for (int k = 0; k < assets::COATS; k++) {
      if (!expand(assets::coat[l][k], coat_[l][k])) return false;
      coatMat_[l][k] = unlit(&coat_[l][k], g3::BlendMode::NONE, 0);
      if (!halve(coat_[l][k], coatHalf_[l][k])) return false;
      coatHalfMat_[l][k] = unlit(&coatHalf_[l][k], g3::BlendMode::NONE, 0);
    }
  }
  if (!expand(assets::heroCoat, heroCoat_[0]) || !halve(heroCoat_[0], heroCoat_[1])) return false;
  for (int i = 0; i < 2; i++) heroMat_[i] = unlit(&heroCoat_[i], g3::BlendMode::NONE, 0);
  // A soft light, for bulbs and flakes
  {
    constexpr int N = 64;
    uint16_t *p = (uint16_t *)platform::alloc(N * N * 2, Memory::FAST);
    if (!p) return false;
    for (int y = 0; y < N; y++) {
      for (int x = 0; x < N; x++) {
        const float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, d = std::sqrt(dx * dx + dy * dy);
        const float halo = std::pow(clamp01(1 - d), 2.2f) * 0.62f, core = smooth(0.30f, 0.12f, d);
        p[y * N + x] = g2::bswap16(g2::colorToRgb565(rgb({halo + core, halo * 0.92f + core, halo * 0.80f + core})));
      }
    }
    glow_ = g2::makeTexture(g2::PixelFormat::RGB565_SWAPPED, N, N, p);
    // and one without a core, for the flash of a firework
    if (!(p = (uint16_t *)platform::alloc(N * N * 2, Memory::FAST))) return false;
    for (int y = 0; y < N; y++) {
      for (int x = 0; x < N; x++) {
        const float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, d = clamp01(1 - std::sqrt(dx * dx + dy * dy));
        const float h = d * d * (3 - 2 * d) + (rnd() - .5f) * .03f * (d > 0);
        p[y * N + x] = g2::bswap16(g2::colorToRgb565(rgb({h, h, h})));
      }
    }
    haze_ = g2::makeTexture(g2::PixelFormat::RGB565_SWAPPED, N, N, p);
  }
  using namespace g3::MaterialFlags;
  farSkyMat_ = unlit(&panorama_[1], g3::BlendMode::NONE, DOUBLE_SIDED);
  skyMat_ = unlit(&panorama_[0], g3::BlendMode::NONE, DOUBLE_SIDED);
  for (float &at : painted_) at = -100;
  skyShader_.vertex = nullptr;
  skyShader_.span = ice::sky;
  skyMat_.shader = farSkyMat_.shader = &skyShader_;
  carouselMat_ = unlit(&carouselTex_[0], g3::BlendMode::NONE, 0);
  goldMat_ = unlit(&envmap_, g3::BlendMode::NONE, ENV_MAP);
  poleMat_ = unlit(nullptr, g3::BlendMode::NONE, DOUBLE_SIDED);
  glowMat_ = unlit(&glow_, g3::BlendMode::ADD, DOUBLE_SIDED | VERTEX_COLOR);
  hazeMat_ = unlit(&haze_, g3::BlendMode::ADD, DOUBLE_SIDED | VERTEX_COLOR);
  sparkMat_ = unlit(nullptr, g3::BlendMode::ADD, VERTEX_COLOR);
  snowMat_ = unlit(nullptr, g3::BlendMode::ALPHA, VERTEX_COLOR);
  snowMat_.diffuse.a = 0.8f;

  // Triangles turned over, so that they face outwards in the mirror
  auto turned = [&](const g3::Primitive &p) {
    uint16_t *ix = (uint16_t *)large(p.indexCount * 2u);
    if (ix) for (int i = 0; i + 2 < p.indexCount; i += 3) ix[i] = p.indices[i], ix[i + 1] = p.indices[i + 2], ix[i + 2] = p.indices[i + 1];
    return ix;
  };
  if (!(horseTurned_ = turned(*assets::horsePrim[2]))) return false;
  verts_ = (g3::Vertex *)large(sizeof(g3::Vertex) * VERTS);
  quadIndices_ = (uint16_t *)large(VERTS / 4 * 6 * 2);
  runIndices_ = (uint16_t *)large(VERTS * 2);
  flakes_ = (vec3f *)large(sizeof(vec3f) * FLAKES);
  if (!split(*assets::carouselPrim, false, sectors_) || !split(*assets::carouselMidPrim, false, midSectors_) || !split(*assets::carouselFarPrim, true, farSectors_) || !split(*assets::carouselFarPrim, false, farUpright_)) return false;
  if (!verts_ || !quadIndices_ || !runIndices_ || !flakes_) return false;
  for (int q = 0; q < VERTS / 4; q++) {
    const int o[6] = {0, 1, 2, 0, 2, 3};
    for (int k = 0; k < 6; k++) quadIndices_[q * 6 + k] = (uint16_t)(q * 4 + o[k]);
  }
  for (int i = 0; i < VERTS; i++) runIndices_[i] = (uint16_t)i;
  for (int i = 0; i < FLAKES; i++) flakes_[i] = {rnd(), rnd(), rnd()};

  const size_t bytes = g3::rig::Instance::bytes(assets::horseScene);
  for (g3::rig::Instance &r : rig_) {
    void *m = platform::alloc(bytes, Memory::FAST);
    if (!m || !r.init(assets::horseScene, m, bytes)) return false;
  }
  for (Shell &s : shells_) s.at = -100;
  return writeCaptions() && writeLogo();
}

// The captions are written once, each with a soft shade behind it
bool Show::writeCaptions() {
  constexpr int ROWS = CAPTION_ROWS;
  const g2::Color dark = g2::makeColor(4, 8, 18);
  constexpr size_t ARENA = 24 * 1024;
  void *arena = platform::alloc(ARENA, platform::Memory::LARGE);
  if (!arena) return false;
  g2::Graphics2D g;
  g.init(arena, ARENA);
  for (int i = 0; i < SHOT_COUNT; i++) {
    if (!SHOTS[i].title[0]) continue;
    uint16_t *p = (uint16_t *)platform::alloc((size_t)w_ * ROWS * 2, platform::Memory::LARGE);
    if (!p) return false;
    g2::Surface surface = g2::makeSurface(g2::PixelFormat::ARGB4444, w_, ROWS, p);
    for (int y = 0; y < ROWS; y++) {
      for (int x = 0; x < w_; x++) {
        const float up = smooth(0, ROWS * .75f, (float)y), side = 1 - smooth(w_ * .45f, w_ * 1.0f, (float)x);
        const int a = (int)(up * side * .56f * 15 + rnd());
        p[y * w_ + x] = (uint16_t)(a << 12 | 0x001);
      }
    }
    g.setTarget(surface);
    g.setTextAlign(g2::TextAlign::LEFT);
    g.setTextShadow(dark, 1, 1);
    g.setFont(assets::fontLarge);
    g.setTextColor(g2::makeColor(255, 226, 164));
    g.drawString(20, 24, SHOTS[i].title);
    g.fillRect(21, 60, 150, 1, g2::makeColor(214, 168, 84));
    g.setFont(assets::fontSmall);
    g.setTextColor(g2::makeColor(214, 220, 232));
    g.drawString(20, 66, SHOTS[i].note);
    caption_[i] = surface;
  }
  return true;
}

// The name of the library is a vector picture with a gradient of gold: 9 ms per frame when
// it is drawn every time. So it is drawn once over black and once over white, which gives
// its color (times its opacity) and how much of the background shows through.
bool Show::writeLogo() {
  constexpr size_t ARENA = 96 * 1024;
  void *arena = platform::alloc(ARENA, platform::Memory::LARGE);
  uint16_t *over[2] = {};
  for (uint16_t *&p : over) p = (uint16_t *)platform::alloc((size_t)w_ * LOGO_ROWS * 2, platform::Memory::LARGE);
  logoThrough_ = (uint8_t *)platform::alloc((size_t)w_ * LOGO_ROWS, platform::Memory::LARGE);
  if (!arena || !over[0] || !over[1] || !logoThrough_) return false;
  g2::Graphics2D g;
  g.init(arena, ARENA);
  for (int i = 0; i < 2; i++) {
    g2::Surface surface = g2::makeSurface(g2::PixelFormat::RGB565_SWAPPED, w_, LOGO_ROWS, over[i]);
    g.setTarget(surface);
    g.clear(i ? g2::Colors::WHITE : g2::Colors::BLACK);
    const float k = (float)w_ * .74f / assets::logo.bounds.width;
    g.setAntialias(true);
    g.pushState();
    g.translate(w_ * .5f, 4);
    g.scale(k);
    g.translate(-assets::logo.bounds.width * .5f, 0);
    g.drawPicture(assets::logo);
    g.popState();
    g.setTextAlign(g2::TextAlign::CENTER);
    g.setFont(assets::fontSmall);
    g.setTextColor(g2::makeColor(232, 214, 178));
    g.drawString(w_ / 2, 122 - LOGO_Y, "M I D N I G H T   C A R O U S E L");
  }
  for (int i = 0; i < w_ * LOGO_ROWS; i++) {
    const int white = (g2::bswap16(over[1][i]) >> 5) & 63, black = (g2::bswap16(over[0][i]) >> 5) & 63;
    logoThrough_[i] = (uint8_t)((std::max(0, white - black) * 32 + 31) / 63);
  }
  logo_ = over[0];
  return true;
}

void Show::drawLogo(const g2::Surface &target, int y, int rows, float strength) const {
  const uint32_t k = (uint32_t)(clamp01(strength) * 32 + .5f);
  auto wide = [](uint16_t v) { const uint32_t c = g2::bswap16(v); return (c | c << 16) & 0x07E0F81Fu; };
  for (int r = std::max(0, LOGO_Y - y); r < rows && y + r < LOGO_Y + LOGO_ROWS; r++) {
    const size_t at = (size_t)(y + r - LOGO_Y) * w_;
    const uint16_t *c = logo_ + at;
    const uint8_t *through = logoThrough_ + at;
    uint16_t *d = (uint16_t *)target.linePtr(r);
    for (int x = 0; x < w_; x++) {
      if (through[x] == 32) continue;
      const uint32_t keep = 32 - (((32 - through[x]) * k) >> 5);
      const uint32_t sum = ((wide(d[x]) * keep + wide(c[x]) * k) >> 5) & 0x07E0F81Fu;
      d[x] = g2::bswap16((uint16_t)(sum | sum >> 16));
    }
  }
}

void Show::feature(const char *n, bool on) {
  if (!std::strcmp(n, "shadow")) shadow_ = on;
  else if (!std::strcmp(n, "dof")) dofOn_ = on;
  else if (!std::strcmp(n, "mirror")) mirror_ = on;
  else if (!std::strcmp(n, "snow")) snowOn_ = on;
  else if (!std::strcmp(n, "ice")) iceOn_ = on;
  else if (!std::strcmp(n, "sky")) sky_ = on;
  else if (!std::strcmp(n, "horses")) horses_ = on;
  else if (!std::strcmp(n, "body")) body_ = on;
  else if (!std::strcmp(n, "glow")) glow_On_ = on;
  else if (!std::strcmp(n, "text")) text_ = on;
  else if (!std::strcmp(n, "aurora")) aurora_On_ = on;
  else std::printf("show: no feature %s\n", n);
}

// ---------------------------------------------------------------------------
// The cameras

Show::Camera Show::direct(float t) const {
  auto k = [&](float a, float b) { return clamp01((t - a) / (b - a)); };
  auto ease = [&](float a, float b) { return smooth(a, b, t); };
  if (t < 13) {   // the dark lake; the lights come on
    const float q = ease(-6, 15);
    return {mix(25, 17.5f, q), mix(1.00f, 0.74f, q), mix(0.9f, 1.7f, q), 0, 0, mix(5.4f, 3.9f, q), 50, 0, 0};
  }
  if (t < 24) {   // around it, low over the ice
    const float q = k(13, 24);
    return {mix(15.5f, 12.6f, q), mix(3.05f, 4.15f, q), mix(1.0f, 2.1f, q), 0, 0, mix(2.7f, 2.5f, q), 52, 0, 1};
  }
  if (t < 35) {   // riding along, beside the horses
    const float q = k(24, 35), a = turn_ + 0.12f;
    return {mix(7.6f, 7.0f, q), a + mix(0.42f, -0.24f, q), mix(1.9f, 2.45f, q), 3.7f, a - 0.10f, mix(1.95f, 2.15f, q), 42, 3.55f, 1};
  }
  if (t < 46) {   // a crane over the tent
    const float q = ease(35, 46);
    return {mix(10.5f, 15.0f, q), mix(5.2f, 6.1f, q), mix(5.4f, 13.0f, q), 0, 0, mix(4.4f, 2.1f, q), 50, 0, 0};
  }
  if (t < 54.5f) {  // they leap
    const float q = k(46, 54.5f);
    return {mix(13.5f, 16.0f, q), horse_[2].pos.x == 0 ? 0 : std::atan2(horse_[2].pos.z, horse_[2].pos.x) + mix(0.30f, 0.05f, q), mix(1.7f, 1.2f, q), 1.5f, 0, mix(2.4f, 1.9f, q), 50, 0, 1};
  }
  if (t < 64) {   // among them, their shadows on the ice
    const float q = k(54.5f, 64), a = std::atan2(horse_[2].pos.z, horse_[2].pos.x);
    return {mix(15.2f, 14.3f, q), a + mix(0.46f, 0.20f, q), mix(1.25f, 2.3f, q), 7.6f, a + 0.05f, mix(1.25f, 1.5f, q), 50, 0, 0};
  }
  if (t < 76) {   // past the camera, then up around the tent, before the moon
    const float q = ease(64, 76), a = herdAt(67.0f) + 0.26f + 0.10f * (t - 67.0f);
    return {mix(19.5f, 22.0f, q), a, mix(1.2f, 1.8f, q), mix(2.5f, 0, q), a, mix(3.0f, 8.4f, q), 58, 0, 0};
  }
  // The finale: closing in, while the herd comes down and crosses in front
  const float q = ease(74, 85), away = ease(86.0f, 92);
  return {mix(27.0f, 20.5f, q) + 4.5f * away, FINALE_AZ + 0.050f * (t - PASS), mix(5.5f, 1.8f, q), 0, 0, mix(7.0f, 6.4f, q) + 2.6f * away, 60, 0, 0};
}

void Show::drag(float dx, float dy) {
  dragAz_ += dx * 0.0062f;
  dragEl_ = std::clamp(dragEl_ + dy * 0.005f, -0.6f, 1.1f);
  idle_ = 0;
}

void Show::launch(const vec3f &from, const vec3f &to, float power, int kind, uint32_t color) {
  Shell &s = shells_[nextShell_];
  nextShell_ = (nextShell_ + 1) % SHELLS;
  s.at = clock_, s.from = from, s.to = to, s.power = power;
  s.kind = kind >= 0 ? kind : (int)(rnd() * 3), s.color = color ? color : FIRE_COLORS[(int)(rnd() * 8) & 7];
}

void Show::tap(int x, int y) {
  const float sx = ((float)x - w_ * 0.5f) / focal_, sy = (h_ * 0.5f - (float)y) / focal_;
  vec3f d = g3::normalize(fwd_ + right_ * sx + up_ * sy);
  const float dist = 42;
  vec3f to = eye_ + d * dist;
  to.y = std::max(to.y, 9.0f);
  launch({to.x * 0.98f, 0, to.z * 0.98f}, to, 1.0f);
}

// ---------------------------------------------------------------------------
// Where everything is at time t

void Show::place(float t, float dt) {
  // The lights: a flicker, then on
  const float on = smooth(9.0f, 10.6f, t);
  const float flick = t < 10.6f && t > 9.0f ? 0.72f + 0.28f * std::sin(t * 47.0f) * std::sin(t * 31.0f) : 1.0f;
  lamp_ = on * flick;  // (steady at 1: an untinted texture is copied, not multiplied)
  // It gathers speed for eight seconds
  constexpr float SPEED = 0.40f;
  auto turnAt = [&](float x) { x -= 10.0f; return SPEED * (x <= 0 ? 0 : (x < 8 ? x * x / 16 : x - 4)); };
  turn_ = turnAt(t);
  const float jumperTime = t * 0.45f;
  for (int i = 0; i < HORSES; i++) {
    Horse &h = horse_[i];
    const float a0 = i * TAU / HORSES;
    const float wake = ALIVE + 0.42f * ((i * 3) % HORSES);  // one after another
    const float leap = wake + 1.5f;
    const float u = t - leap;                                // since it left
    h.scale = 0.90f;
    h.alive = smooth(wake, wake + 1.3f, t);
    const float bob = 0.26f * std::sin(turn_ * 3.4f + i * 2.4f) * smooth(10, 14, t) * (1 - h.alive);
    float a = turn_ + a0, r = RING, y = 0.62f + bob;
    float speed = SPEED * RING, climb = 0;
    if (u > 0) {
      // Around the lake, faster; those behind catch up
      const float run = 0.60f, e = clamp01(u / 3);
      a = turnAt(leap) + a0 + SPEED * u + (run - SPEED) * (u < 3 ? u * u / 6 : u - 1.5f);
      a -= smooth(0, 7.5f, u) * (a0 - (i % 2 ? 0.17f : 0) - (i / 2) * 0.36f);
      const float lane = 9.0f + 1.35f * (i % 2) + 0.25f * std::sin(t * 0.7f + i);
      r = mix(RING, lane, smooth(0, 1.9f, u));
      speed = mix(SPEED * RING, run * lane, e);
      // the leap off the floor, down to the ice
      const float q = clamp01(u / 1.35f);
      y = mix(0.62f, 0.0f, q) + 1.25f * 4 * q * (1 - q);
      if (q < 1) climb = (-0.62f + 5 * (1 - 2 * q)) / 1.35f / 6.0f;
      const float v = t - ASCENT - 0.55f * i;
      if (v > 0) {
        const float s = v < 4 ? v * v / 8 : v - 2;         // meters per second in the end
        const float top = 15.5f;
        y = top * (1 - std::exp(-s * 1.05f / top * 1.6f)) + 0.35f * std::sin(t * 1.1f + i);
        climb = 0.42f * smooth(0, 2.5f, v) * std::exp(-s * 0.075f);
        r = mix(r, 8.4f + 0.7f * (i % 3), smooth(0, 8, v));
        // Then they spread out to a wide ring around the carousel, low in front of the
        // camera and high behind the tent, which at last draws together over the spire
        const float ring = smooth(72.5f, 78.5f, t), lift = smooth(86.4f, 91.0f, t);
        if (ring > 0) {
          a = mix(a, herdAt(t) + (i - 3.5f) * TAU / HORSES, ring);
          const float front = std::cos(a - FINALE_AZ), side = std::sin(a - FINALE_AZ);
          const float wave = 0.25f * std::sin(t * 1.3f + i * 2);
          r = mix(r, mix(12.4f + 0.7f * (i % 2), 7.6f, lift), ring);
          y = mix(y, mix(5.0f - 3.3f * front, 11.0f - 1.0f * front, lift) + wave, ring);
          climb = mix(climb, 0.26f * side * (1 - lift) + 0.30f * std::sin(PI * lift), ring);
        }
      }
    }
    h.aloft = u > 0;
    h.phase += dt * mix(0.5f, 0.42f + speed * 0.21f, h.alive);
    h.phase -= std::floor(h.phase);
    h.pos = polar(r, a, y);
    h.yaw = -a - PI / 2 + (u > 0 ? 0.42f * (1 - smooth(0.4f, 2.2f, u)) * smooth(0, 0.3f, u) : 0);
    h.pitch = climb;

    g3::rig::Instance &rig = rig_[i];
    rig.pose(assets::jumper, jumperTime + i * 0.37f);
    if (h.alive > 0) {
      const float d = g3::rig::durationOf(assets::gallop);
      rig.blend(assets::gallop, h.phase * d, h.alive);
      // it looks around as it wakes
      const float look = smooth(wake - 1.2f, wake - 0.4f, t) * (1 - smooth(wake + 0.8f, wake + 1.8f, t));
      rig.rotate(assets::NODE_NECK_, 0.25f * look * std::sin((t - wake) * 5.0f), {0, 0, 1});
    }
    rig.update();
  }

  // Golden dust behind the horses
  const float want = 70.0f * smooth(ALIVE + 2, ALIVE + 5, t) + 60.0f * smooth(ASCENT, ASCENT + 5, t);
  sparkDebt_ = std::min(sparkDebt_ + want * dt, 24.0f);
  while (sparkDebt_ >= 1) {
    sparkDebt_ -= 1;
    const Horse &h = horse_[(int)(rnd() * HORSES) & 7];
    if (!h.aloft) continue;
    Spark &s = sparks_[nextSpark_];
    nextSpark_ = (nextSpark_ + 1) % SPARKS;
    const float back = -0.9f + rnd() * 1.4f;
    s.p = h.pos + vec3f{std::cos(h.yaw) * back + (rnd() - .5f) * .5f, 0.15f + rnd() * 1.1f, -std::sin(h.yaw) * back + (rnd() - .5f) * .5f};
    s.v = {(rnd() - .5f) * .7f, 0.35f + rnd() * .7f, (rnd() - .5f) * .7f};
    s.span = s.life = 1.0f + rnd() * 1.5f;
    s.hue = (uint8_t)(rnd() * 3);
  }
  for (Spark &s : sparks_) {
    if (s.life <= 0) continue;
    s.life -= dt;
    s.p = s.p + s.v * dt;
    s.v = s.v + vec3f{0, -0.85f * dt, 0};
    if (s.p.y < 0.02f) s.p.y = 0.02f, s.v = {0, 0, 0};
  }

  // The fireworks of the finale
  if (t < FIRES[0].at - RISE) nextFire_ = 0;
  while (nextFire_ < FIRE_COUNT && t >= FIRES[nextFire_].at - RISE) {
    const Fire &f = FIRES[nextFire_++];
    if (t > f.at - RISE + 0.5f) continue;   // (after a jump)
    const float az = FINALE_AZ + PI + f.across;
    launch(polar(f.r, az, 0), polar(f.r + 2, az + .02f, f.y), f.power, f.kind, f.color);
  }
}

// ---------------------------------------------------------------------------
// The scene

void Show::putSky(g3::Graphics3D &g, const vec3f &eye, float az, float half, float t, bool mirrored) {
  constexpr int SEG = 36;
  constexpr float R = 400;
  const float flip = mirrored ? -1.0f : 1.0f;
  (void)t;
  const int first = (int)std::floor((az - half) / TAU * SEG), last = (int)std::ceil((az + half) / TAU * SEG);
  const int n = std::min(last - first, SEG);
  // The strip of the panorama, and above it its sky once more, turned over
  int v = 0;
  const float TOP = 0.90f;
  for (int i = 0; i <= n; i++) {
    const float a = (first + i) * TAU / SEG, u = (first + i) / (float)SEG + 0.5f + 1.0f;
    const vec3f d = {std::cos(a) * R, 0, std::sin(a) * R};
    const float ys[3] = {0, PANORAMA_TAN * R, PANORAMA_TAN * (1 + TOP) * R}, vs[3] = {0.9985f, 0.0015f, TOP};
    for (int j = 0; j < 3; j++) verts_[v++] = {{eye.x + d.x, flip * (eye.y * flip + ys[j]), eye.z + d.z}, {0, 1, 0}, {u, vs[j]}, g3::VERTEX_WHITE};
  }
  uint16_t ix[(SEG + 1) * 12];
  int m = 0;
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < 2; j++) {
      const int a = i * 3 + j;
      const int q[6] = {a, a + 3, a + 4, a, a + 4, a + 1};
      for (int k : q) ix[m++] = (uint16_t)k;
    }
  }
  g3::VertexBuffer vb = {(uint16_t)v, verts_};
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)m, &vb, ix, mirrored ? &farSkyMat_ : &skyMat_});

}

// The aurora changes slowly, so it is painted into the panorama, a few columns
// per frame, and costs nothing when the sky is drawn: two curtains far away,
// their folds wandering.
void Show::paintAurora(int chunk, float t) {
  constexpr int STEP = 16;
  const int W = nightSky_.width, H = nightSky_.height, x0 = chunk * CHUNK_W;
  const float power = 0.34f + 0.66f * smooth(38, 72, t);
  struct Column { int32_t v, dv; uint16_t u; uint16_t k[3]; } col[2][CHUNK_W];
  for (int c = 0; c < 2; c++) {
    float e[CHUNK_W / STEP + 1][4];
    for (int i = 0; i <= CHUNK_W / STEP; i++) {
      const float x = ((float)(x0 + i * STEP) / W - .5f) * TAU, a = x - 0.05f * std::sin(x * 11 + t * .11f + c * 3);
      const float fold = std::sin(a * 3 + t * .05f + c * 2) * .6f + std::sin(a * 7 - t * .083f + c) * .4f;
      e[i][0] = (c ? 0.36f : 0.28f) + 0.075f * fold;
      e[i][1] = 0.46f + 0.12f * std::sin(a * 5 + t * .07f);
      e[i][2] = power * clamp01(0.55f + 0.60f * std::sin(a * 2 + 1.3f + c * 1.9f + t * .04f) + 0.2f * fold);
      e[i][3] = (a * (c ? 7 : 5) / TAU + fold * 0.10f + t * (c ? -.006f : .008f) + 16) * aurora_.width;
    }
    for (int i = 0; i < CHUNK_W; i++) {
      const float f = (float)(i % STEP) / STEP, *p = e[i / STEP], *q = p + 4;
      const float low = mix(p[0], q[0], f), height = mix(p[1], q[1], f), glow = mix(p[2], q[2], f) * 256;
      Column &o = col[c][i];
      // rows of the panorama go down evenly in the tangent of the elevation
      const float unit = aurora_.height * 65536.0f / height;
      o.v = (int32_t)((low + height - PANORAMA_TAN) * unit), o.dv = (int32_t)(PANORAMA_TAN / H * unit);
      o.u = (uint16_t)((int)mix(p[3], q[3], f) & (aurora_.width - 1));
      o.k[0] = (uint16_t)(glow * (c ? .75f : 1)), o.k[1] = (uint16_t)(glow * (c ? .55f : 1)), o.k[2] = (uint16_t)(glow * (c ? 1 : .9f));
    }
  }
  // irregular, for a regular pattern shows as rings where the sky is scaled
  auto noise = [](int px, int py) { uint32_t n = (uint32_t)px * 0x9E3779B1u ^ (uint32_t)py * 0x85EBCA77u; n ^= n >> 15; return (n * 0x2C1B3C6Du) >> 24; };
  const int32_t end = aurora_.height << 16;
  for (int y = 0; y < H; y++) {
    const uint16_t *in = (const uint16_t *)nightSky_.linePtr(y) + x0;
    uint16_t *out = (uint16_t *)panorama_[0].linePtr(y) + x0;
    if (y > H * 3 / 4) break;   // below the curtains' feet nothing changes
    for (int x = 0; x < CHUNK_W; x++) {
      uint32_t r = 0, g = 0, b = 0;
      for (int c = 0; c < 2; c++) {
        Column &o = col[c][x];
        if ((uint32_t)o.v < (uint32_t)end) {
          const uint32_t a = g2::bswap16(((const uint16_t *)aurora_.linePtr(o.v >> 16))[o.u]);
          r += (a >> 11) * o.k[0], g += ((a >> 5) & 63) * o.k[1], b += (a & 31) * o.k[2];
        }
        o.v += o.dv;
      }
      if (!(r | g | b)) { out[x] = in[x]; continue; }
      const uint32_t s = g2::bswap16(in[x]), d = noise(x0 + x, y);
      r = (s >> 11) + ((r + d) >> 8), g = ((s >> 5) & 63) + ((g + d) >> 8), b = (s & 31) + ((b + d) >> 8);
      out[x] = g2::bswap16((uint16_t)(std::min<uint32_t>(r, 31) << 11 | std::min<uint32_t>(g, 63) << 5 | std::min<uint32_t>(b, 31)));
    }
    if (y & 1) {
      const uint16_t *up = (const uint16_t *)panorama_[0].linePtr(y - 1) + x0;
      uint16_t *half = (uint16_t *)panorama_[1].linePtr(y / 2) + x0 / 2;
      for (int x = 0; x < CHUNK_W; x += 2) {
        auto wide = [](uint16_t v) { const uint32_t c = g2::bswap16(v); return (c | c << 16) & 0x07E0F81Fu; };
        const uint32_t m = ((wide(up[x]) + wide(up[x + 1]) + wide(out[x]) + wide(out[x + 1])) >> 2) & 0x07E0F81Fu;
        half[x / 2] = g2::bswap16((uint16_t)(m | m >> 16));
      }
    }
  }
  painted_[chunk] = t;
}

// Whatever is in view and old is painted now (after a cut), else one piece in turn
void Show::keepAurora(float az, float half, float t) {
  if (!aurora_On_) return;
  const int first = (int)std::floor(((az - half) / TAU + 1.5f) * CHUNKS), last = (int)std::floor(((az + half) / TAU + 1.5f) * CHUNKS);
  const int n = std::min(last - first + 1, CHUNKS);
  for (int i = 0; i < n; i++) {
    const int c = (first + i) & (CHUNKS - 1);
    if (std::fabs(painted_[c] - t) > 9.0f) paintAurora(c, t);
  }
  if (pictures_ & 1) return;   // (6 ms a piece: every second picture)
  nextChunk_ = (nextChunk_ + 1) % n;
  const int c = (first + nextChunk_) & (CHUNKS - 1);
  if (painted_[c] != t) paintAurora(c, t);
}

void Show::lightHorse(g3::Graphics3D &g, int i, const vec3f &flash) {
  const Horse &h = horse_[i];
  const float r = std::sqrt(h.pos.x * h.pos.x + h.pos.z * h.pos.z) + 1e-3f;
  const vec3f out = {h.pos.x / r, 0, h.pos.z / r};
  const float away = smooth(4.6f, 8.0f, r + h.pos.y * 0.3f);
  // Under the canopy the light falls from its rim; out on the ice it comes from the carousel
  const vec3f from = g3::normalize(vec3f{out.x * mix(-.5f, .9f, away), mix(-.75f, -.42f + h.pos.y * .10f, away), out.z * mix(-.5f, .9f, away)});
  const float k = lamp_ * mix(0.84f, 0.85f, away);
  g.enableParallelLight(from, {k, k * .80f, k * .54f, 1});
  const float f = lamp_ * mix(0.46f, 0.34f, away);
  g.enableEnvironmentLight({.13f + f + flash.x * .5f, .17f + f * .74f + flash.y * .5f, .27f + f * .42f + flash.z * .5f, 1});
}

void Show::putHorse(g3::Graphics3D &g, int i, int lod, bool turned) {
  if (!horses_) return;
  const Horse &h = horse_[i];
  g.pushState();
  g.translate(h.pos);
  g.rotate(h.yaw, 0, 1, 0);
  if (h.pitch != 0) g.translate(0, 1.0f, 0), g.rotate(h.pitch, 0, 0, 1), g.translate(0, -1.0f, 0);
  g.scale(h.scale, h.scale, h.scale);
  // The skeleton is the same for every level of detail
  g.setSkin(rig_[i].joints(*assets::horseSkin[0]), assets::horseSkin[0]->jointCount);
  const bool hero = lod == HERO && coatOf(i) == 0;
  if (lod == HERO) lod = 0;
  g3::Primitive p = hero ? *assets::heroPrim : *assets::horsePrim[lod];
  // A coat has about 0.31 of its width per meter; half of it where that is much finer than the pixels
  const int width = hero ? heroCoat_[0].width : coat_[lod][0].width;
  const bool half = width * 0.31f * g3::length(h.pos + vec3f{0, 1, 0} - eye_) > 1.75f * focal_;
  p.material = hero ? &heroMat_[half] : half ? &coatHalfMat_[lod][coatOf(i)] : &coatMat_[lod][coatOf(i)];
  if (turned) p.indices = horseTurned_;
  g.putPrimitive(p);
  g.setSkin(nullptr, 0);
  g.popState();
}

bool Show::inView(vec3f p, float radius, bool mirrored) const {
  if (mirrored) p.y = -p.y;
  p = p - eye_;
  const float d = g3::dot(p, fwd_);
  if (d < Z_NEAR - radius) return false;
  const float side = d * tanHalf_, slack = radius * std::sqrt(1 + tanHalf_ * tanHalf_);
  return std::fabs(g3::dot(p, right_)) * h_ / w_ < side + slack && std::fabs(g3::dot(p, up_)) < side + slack;
}

bool Show::split(const g3::Primitive &p, bool turned, Sectors &out) {
  out.indices = (uint16_t *)platform::alloc(p.indexCount * 2u, platform::Memory::LARGE);
  if (!out.indices) return false;
  const g3::VertexBuffer &vb = *p.vertexBuffer;
  int n = 0;
  for (int k = 0; k < 8; k++) {
    out.start[k] = (uint16_t)n;
    for (int i = 0; i + 2 < p.indexCount; i += 3) {
      float x = 0, z = 0;
      for (int j = 0; j < 3; j++) {
        const g3::PackedVertex &v = vb.packed[p.indices[i + j]];
        x += v.position[0] * vb.scale.x + vb.bias.x, z += v.position[2] * vb.scale.z + vb.bias.z;
      }
      if (((int)std::floor((std::atan2(z, x) / TAU + 1) * 8 + 1e-3f) & 7) != k) continue;
      out.indices[n++] = p.indices[i];
      out.indices[n++] = p.indices[i + (turned ? 2 : 1)];
      out.indices[n++] = p.indices[i + (turned ? 1 : 2)];
    }
  }
  out.start[8] = (uint16_t)n;
  return true;
}

void Show::putSectors(g3::Graphics3D &g, const g3::Primitive &prim, const Sectors &s, const g3::Material *m, bool mirrored) {
  g3::Primitive p = prim;
  p.material = m;
  for (int k = 0; k < 8; k++) {
    // two balls hold an eighth: the canopy, and the floor with what stands on it
    const float a = turn_ + (k + .5f) * TAU / 8;
    if (!inView(polar(3.4f, a, 5.6f), 3.7f, mirrored) && !inView(polar(3.4f, a, .8f), 3.7f, mirrored)) continue;
    p.indices = s.indices + s.start[k], p.indexCount = (uint16_t)(s.start[k + 1] - s.start[k]);
    if (p.indexCount) g.putPrimitive(p);
  }
}

void Show::putGlows(g3::Graphics3D &g, const vec3f &right, const vec3f &up, const vec3f &eye, float t, bool mirrored) {
  if (lamp_ <= 0.01f || !glow_On_) return;
  int v = 0;
  const vec3f u = mirrored ? vec3f{up.x, up.y, up.z} : up;
  auto put = [&](const vec3f &p, float size, float k, int hue) {
    if (v + 4 > VERTS || k <= 0.02f) return;
    const vec3f c = hue == 0 ? vec3f{1, .78f, .46f} : (hue == 1 ? vec3f{1, .52f, .30f} : vec3f{.95f, .92f, .85f});
    const g2::Color col = rgb(c * k);
    const vec3f q = {p.x, mirrored ? -p.y : p.y, p.z};
    const vec3f a = right * size, b = u * size;
    verts_[v++] = {q - a + b, {0, 1, 0}, {0, 0}, col};
    verts_[v++] = {q - a - b, {0, 1, 0}, {0, 1}, col};
    verts_[v++] = {q + a - b, {0, 1, 0}, {1, 1}, col};
    verts_[v++] = {q + a + b, {0, 1, 0}, {1, 0}, col};
  };
  const float ea = std::atan2(eye.z, eye.x), er = std::sqrt(eye.x * eye.x + eye.z * eye.z);
  // The rim comes on lamp by lamp around the circle
  const float sweep = smooth(9.0f, 11.2f, t) * 1.05f;
  auto facing = [&](float a, float r) { return std::cos(a - ea) * er > r * (eye.y > 5 ? -9.0f : 0.6f); };
  for (int k = 0; k < 48; k++) {
    const float a = turn_ + TAU * (k + .5f) / 48;
    if ((float)((k * 7) % 48) / 48 > sweep || (mirrored && (k & 1))) continue;
    const float chase = 0.62f + 0.38f * std::sin(k * TAU / 4 - t * 4.2f);
    if (facing(a, 5.46f)) put(polar(5.50f, a, 4.62f), mirrored ? .30f : .20f, chase, 0);
    if (facing(a, 5.8f)) put(polar(5.82f, a, .10f), mirrored ? .26f : .15f, 0.55f + 0.45f * std::sin(k * TAU / 3 + t * 3), 1);
  }
  static const float TR[5] = {5.30f, 4.4f, 3.2f, 2.0f, .95f}, TY[5] = {4.70f, 5.05f, 5.45f, 5.92f, 6.50f};
  if (sweep >= 1) for (int k = 0; k < 8; k++) {
    const float a = turn_ + TAU * k / 8;
    if (std::cos(a - ea) < (eye.y > 7 ? -2.0f : -.25f)) continue;
    for (int j = 0; j < 6; j++) {
      const float s = (.08f + .174f * j) * 4;
      const int i = std::min((int)s, 3);
      const float f = s - i;
      put(polar(mix(TR[i], TR[i + 1], f) + .03f, a, mix(TY[i], TY[i + 1], f) + .09f), .17f, 0.6f + 0.4f * std::sin(j * 1.05f - t * 3.3f), 0);
    }
  }
  put({0, 8.02f, 0}, 0.95f, 0.70f * lamp_, 0);  // the star
  if (!v) return;
  g3::VertexBuffer vb = {(uint16_t)v, verts_};
  g.setDepthBias(-0.0004f);
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(v / 4 * 6), &vb, quadIndices_, &glowMat_});
  g.setDepthBias(0);
}

void Show::putSparks(g3::Graphics3D &g, bool mirrored) {
  static const vec3f HUES[3] = {{1, .72f, .30f}, {1, .88f, .62f}, {1, .52f, .22f}};
  for (int size = 1; size <= 2; size++) {
    int v = 0;
    for (int i = 0; i < SPARKS; i++) {
      const Spark &s = sparks_[i];
      if (s.life <= 0 || (i & 1) != size - 1) continue;
      const float k = clamp01(s.life / s.span * 1.6f) * (0.65f + 0.35f * std::sin(s.life * 21.0f + i));
      verts_[v++] = {{s.p.x, mirrored ? -s.p.y : s.p.y, s.p.z}, {0, 1, 0}, {0, 0}, rgb(HUES[s.hue] * k)};
    }
    if (!v) continue;
    g3::VertexBuffer vb = {(uint16_t)v, verts_};
    g.setPointSize(size);
    g.putPrimitive({g3::PrimitiveType::POINTS, 0, (uint16_t)v, &vb, runIndices_, &sparkMat_});
  }
}

void Show::putFireworks(g3::Graphics3D &g, const vec3f &right, const vec3f &up, bool mirrored) {
  const float flip = mirrored ? -1.0f : 1.0f;
  constexpr int MOST = 128;
  // A spiral over the sphere: its angles are always the same
  static float turnC[MOST], turnS[MOST];
  if (turnC[0] == 0) for (int k = 0; k < MOST; k++) turnC[k] = std::cos(k * 2.399963f), turnS[k] = std::sin(k * 2.399963f);
  vec3f heads[MOST];
  g2::Color colors[MOST];
  auto hash = [](uint32_t x) { x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15; return (float)(x & 0xFFFF) / 65536.0f; };
  auto lines = [&](int v) {
    if (!v) return;
    g3::VertexBuffer vb = {(uint16_t)v, verts_};
    g.putPrimitive({g3::PrimitiveType::LINES, 0, (uint16_t)v, &vb, runIndices_, &sparkMat_});
  };
  auto points = [&](int n, int size) {
    if (!n) return;
    for (int k = 0; k < n; k++) verts_[k] = {heads[k], {0, 1, 0}, {0, 0}, colors[k]};
    g3::VertexBuffer vb = {(uint16_t)n, verts_};
    g.setPointSize(size);
    g.putPrimitive({g3::PrimitiveType::POINTS, 0, (uint16_t)n, &vb, runIndices_, &sparkMat_});
  };
  for (int si = 0; si < SHELLS; si++) {
    const Shell &s = shells_[si];
    const float t = clock_ - s.at;
    const bool giant = s.power > 2, willow = s.kind == WILLOW;
    const float life = giant ? 6.4f : (willow ? 3.4f : 2.5f), e = t - RISE;
    if (t < 0 || e > life) continue;
    const vec3f base = {((s.color >> 16) & 255) / 255.0f, ((s.color >> 8) & 255) / 255.0f, (s.color & 255) / 255.0f};
    int v = 0, n = 0;
    if (e < 0) {
      auto at = [&](float q) { q = clamp01(q); q = 1 - (1 - q) * (1 - q); vec3f p = g3::lerp(s.from, s.to, q); p.y *= flip; return p; };
      for (int k = 0; k < 5; k++) {
        const float q = (t - k * .05f) / RISE, f = 1 - k * .2f;
        verts_[v++] = {at(q), {0, 1, 0}, {0, 0}, rgb(vec3f{1, .75f, .45f} * f)};
        verts_[v++] = {at(q - .04f), {0, 1, 0}, {0, 0}, rgb(vec3f{1, .75f, .45f} * (f * .8f))};
      }
      lines(v);
      continue;
    }
    const int count = mirrored ? (giant ? 60 : 36) : (giant ? MOST : (willow ? 80 : 90));
    const float drag = willow ? 1.1f : 1.8f, v0 = (willow ? 13.0f : 20.0f) * s.power, gravity = giant ? 0.85f : (willow ? 2.0f : 1.0f);
    // How far the stars are after q seconds, the same for all of them
    struct Reach { float k, fall; };
    auto after = [&](float q) { q = std::max(q, 0.0f); return Reach{(1 - std::exp(-drag * q)) / drag * v0, gravity * q * q}; };
    auto at = [&](const vec3f &d, const Reach &q) {
      vec3f p = s.to + d * q.k;
      p.y = std::max(p.y - q.fall, 0.0f) * flip;
      return p;
    };
    // Each star draws a tail behind it that cools from the color of the head to embers
    const float fade = clamp01((life - e) / (life * (giant ? .42f : .6f))), born = clamp01(.25f + e * 5);
    const int parts = mirrored ? 1 : (giant ? 3 : 2);
    const float tail = giant ? .52f : (willow ? .42f : .16f);
    Reach reach[4];
    for (int j = 0; j <= parts; j++) reach[j] = after(e - tail * j);
    const uint32_t blink = (uint32_t)(clock_ * 24) * 131u;
    for (int k = 0; k < count; k++) {
      const float y = 1 - 2 * (k + .5f) / count, r = std::sqrt(1 - y * y), ca = turnC[k], sa = turnS[k];
      vec3f d = {r * ca, y, r * sa};
      const bool ring = s.kind == RINGED && k % 3 == 0, core = !willow && !ring && k % 4 == 1;
      if (ring) d = {ca, .22f * sa * (3 - 4 * sa * sa), sa};
      d = d * ((core ? .5f : 0.86f) + 0.20f * hash(k * 31u + si * 977u));
      const float tw = e > life * .4f ? 0.45f + 0.55f * hash(blink + k) : 1.0f;
      vec3f c = willow ? (giant ? vec3f{1, .66f, .24f} : vec3f{1, .74f, .36f}) : g3::lerp(vec3f{1, .96f, .9f}, base, clamp01(e * 4));
      if (ring || core) c = {1, .90f, .70f};
      c = c * (fade * born);
      vec3f p = at(d, reach[0]);
      if (n < MOST) heads[n] = p, colors[n++] = rgb(c * (tw * 1.1f));
      const vec3f ember = willow ? vec3f{1.0f, .42f, .10f} : mul(c, base) * .8f;
      for (int j = 0; j < parts; j++) {
        const float q0 = (float)j / parts, q1 = (float)(j + 1) / parts, back = e - tail * (j + 1);
        const vec3f p1 = at(d, reach[j + 1]);
        const float f = fade * born * (mirrored ? .8f : 1);
        verts_[v++] = {p, {0, 1, 0}, {0, 0}, rgb(g3::lerp(c, ember * f, q0) * (1 - .7f * q0))};
        verts_[v++] = {p1, {0, 1, 0}, {0, 0}, rgb(g3::lerp(c, ember * f, q1) * (1 - .7f * q1))};
        p = p1;
        if (back <= 0) break;
      }
      if (v + 2 * parts > VERTS) lines(v), v = 0;
    }
    lines(v);
    points(n, mirrored ? 3 : 2);
    // Glitter that stays hanging in the tails of the willows
    if (willow && !mirrored && e > .5f) {
      n = 0;
      const uint32_t tick = (uint32_t)(clock_ * 15);
      Reach along[8];
      for (int j = 0; j < 8; j++) along[j] = after(e - (j + .5f) / 8 * tail * parts * 1.5f);
      for (int k = 0; k < (giant ? 100 : 60); k++) {
        const uint32_t seed = tick * 7919u + k * 104729u + si;
        const int i = (int)(hash(seed) * count);
        const float y = 1 - 2 * (i + .5f) / count, r = std::sqrt(1 - y * y);
        const vec3f d = vec3f{r * turnC[i], y, r * turnS[i]} * (0.86f + 0.20f * hash(i * 31u + si * 977u));
        heads[n] = at(d, along[(int)(hash(seed + 77) * 8) & 7]), colors[n++] = rgb(vec3f{1, .86f, .60f} * (fade * (.4f + .6f * hash(seed + 5))));
      }
      points(n, giant ? 2 : 1);
    }
    // The flash, and the smoke it lights; in the ice a broad glow of its color
    const float stay = giant ? 2.8f : (mirrored ? 1.7f : 1.0f);
    if (e < stay) {
      const float q = 1 - e / stay, k = q * q * (mirrored ? .8f : .75f), size = (mirrored ? 7.0f + e * 4 : 5.0f + e * (giant ? 2.2f : 5.0f)) * std::min(s.power, 1.9f);
      vec3f c = s.to;
      c.y *= flip;
      const g2::Color col = rgb(g3::lerp(vec3f{1, 1, 1}, base, clamp01((mirrored ? .8f : .45f) + e * 2)) * k);
      verts_[0] = {c - right * size + up * size, {0, 1, 0}, {0, 0}, col};
      verts_[1] = {c - right * size - up * size, {0, 1, 0}, {0, 1}, col};
      verts_[2] = {c + right * size - up * size, {0, 1, 0}, {1, 1}, col};
      verts_[3] = {c + right * size + up * size, {0, 1, 0}, {1, 0}, col};
      g3::VertexBuffer vb = {4, verts_};
      g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &vb, quadIndices_, &hazeMat_});
    }
  }
}

void Show::putSnow(g3::Graphics3D &g, const vec3f &eye, const vec3f &fwd, float t) {
  // A box of snow that goes with the eye, its flakes staying in the world
  const float B = 17.0f;
  const vec3f c = eye + fwd * (B * .48f);
  const vec3f wind = {0.55f * t + 0.5f * std::sin(t * .21f), -0.95f * t, 0.22f * t};
  const vec3f o = c - vec3f{B, B, B} * .5f;
  // In units of the box; 64 keeps the numbers positive for fraction()
  const float in = 1 / B;
  const vec3f w = {(wind.x - o.x) * in + 64, (wind.y - o.y) * in + 64, (wind.z - o.z) * in + 64};
  const float fall = wind.y * in;
  int count[3] = {0, 0, 0};
  const int flakes = lamp_ > .5f ? FLAKES * 3 / 4 : FLAKES;   // (the busy shots do with fewer)
  for (int i = 0; i < flakes; i++) {
    const vec3f &f = flakes_[i];
    float sway = fraction(t * (0.11f + f.x * .16f) + f.y) * 2 - 1;   // about a sine
    sway = 4 * sway * (1 - std::fabs(sway)) * 0.25f * in;
    const vec3f p = {o.x + B * fraction(f.x + w.x + sway), o.y + B * fraction(f.y + w.y + fall * (.4f * f.z - .2f) + 32), o.z + B * fraction(f.z + w.z)};
    if (p.y < 0.02f) continue;
    const float d = g3::dot(p - eye, fwd);
    if (d < 0.5f) continue;
    const int s = d < 2.6f ? 2 : (d < 6.0f ? 1 : 0);
    const float r2 = p.x * p.x + p.z * p.z, k = lamp_ / (1 + r2 * .012f);
    verts_[s * FLAKES + count[s]++] = {p, {0, 1, 0}, {0, 0}, rgb({.50f + k * .5f, .56f + k * .34f, .68f + k * .1f})};
  }
  for (int s = 0; s < 3; s++) {
    if (!count[s]) continue;
    g3::VertexBuffer vb = {(uint16_t)count[s], verts_ + s * FLAKES};
    g.setPointSize(s + 1);
    g.putPrimitive({g3::PrimitiveType::POINTS, 0, (uint16_t)count[s], &vb, runIndices_, &snowMat_});
  }
}

void Show::build(Scene &s, float t, float dt) {
  g3::Graphics3D &g = s.g3d;
  mark_ = nowUs();
  place(t, dt);
  lap(PLACE);

  // --- the camera
  Camera cam = direct(t);
  if (cam.tr > 0 && t >= 46 && t < 54.5f) cam.taz = cam.az;
  idle_ += dt;
  if (idle_ > 5) {
    const float k = std::exp(-dt * 0.9f);
    dragAz_ *= k, dragEl_ *= k;
  }
  const vec3f target = polar(cam.tr, cam.taz, cam.ty);
  vec3f eye = polar(cam.r, cam.az, cam.y);
  if (dragAz_ != 0 || dragEl_ != 0) {
    const vec3f d = eye - target;
    const float hr = std::sqrt(d.x * d.x + d.z * d.z), dist = g3::length(d);
    const float az = std::atan2(d.z, d.x) + dragAz_, el = std::clamp(std::atan2(d.y, hr) + dragEl_, -1.2f, 1.35f);
    eye = target + polar(dist * std::cos(el), az, dist * std::sin(el));
  }
  eye.y = std::max(eye.y, 0.45f);
  const float tanHalf = std::tan(cam.fov * PI / 360), aspect = (float)w_ / h_;
  g.setPerspectiveProjection(cam.fov * PI / 180, aspect, Z_NEAR, Z_FAR);
  const vec3f fwd = g3::normalize(target - eye), right = g3::normalize(g3::cross(fwd, {0, 1, 0})), up = g3::cross(right, fwd);
  eye_ = eye, fwd_ = fwd, right_ = right, up_ = up, focal_ = h_ * .5f / tanHalf, tanHalf_ = tanHalf;
  const float viewAz = std::atan2(fwd.z, fwd.x);
  // (a view tilted up or down sees more of the horizon to the sides)
  const float halfAz = std::min(PI, std::atan(tanHalf * aspect / std::max(.12f, std::sqrt(1 - fwd.y * fwd.y) - std::fabs(fwd.y) * tanHalf)) + .06f);

  // --- light that is everywhere: the flashes of the fireworks
  vec3f flash = {0, 0, 0};
  for (const Shell &q : shells_) {
    const float e = clock_ - q.at - 1.25f;
    if (e < 0 || e > 2) continue;
    const float k = std::exp(-e * 2.4f) * .34f * std::min(q.power, 1.4f);
    flash = flash + vec3f{((q.color >> 16) & 255) / 255.0f, ((q.color >> 8) & 255) / 255.0f, (q.color & 255) / 255.0f} * k;
  }
  flash_ = flash;
  const vec3f night = {.085f, .115f, .19f};
  auto tinted = [&](const vec3f &c) { return g3::colorf{clamp01(c.x), clamp01(c.y), clamp01(c.z), 1}; };
  const vec3f paint = night * (1.25f * (1 - lamp_)) + vec3f{1, 1, 1} * lamp_ + flash * .25f;
  g3::Material body = carouselMat_, gold = goldMat_, pole = poleMat_;
  body.diffuse = tinted(paint), gold.diffuse = tinted(mul(vec3f{1, .80f, .48f}, paint));
  pole.diffuse = tinted(mul(vec3f{.80f, .55f, .24f}, paint));

  const bool closeUp = cam.focus > 0 && dragAz_ == 0 && dragEl_ == 0;
  // One sector (about 4.3 m across) has the whole width of the texture
  const float reach = std::max(1.0f, g3::length(eye - vec3f{0, std::min(eye.y, 4.0f), 0}) - 5.0f);
  auto levelFor = [&](float d) {
    int l = 0;
    for (float q = carouselTex_[0].width * d / (4.3f * focal_); q > 1.8f && l < 3; q *= .5f) l++;
    return l;
  };
  body.texture = &carouselTex_[std::min(3, levelFor(reach) + (closeUp ? 1 : 0))];   // (blurred there)
  g3::Material bodyFar = body;
  bodyFar.texture = &carouselTex_[std::max(1, levelFor(reach + 3))];

  g3::Material brass = poleMat_;
  brass.flags = 0;
  brass.diffuse = brass.ambient = tinted(mul(vec3f{1, .72f, .34f}, paint));

  s.ice.eye = eye, s.ice.fwd = fwd, s.ice.right = right, s.ice.up = up;
  s.ice.focal = focal_, s.ice.cx = w_ * .5f, s.ice.cy = h_ * .5f;
  s.ice.moon = vec3f{.155f, .205f, .315f} + flash * .55f;
  s.ice.lamp = vec3f{1.0f, .63f, .25f} * (lamp_ * .86f);
  s.ice.maps = iceMaps_;
  static uint32_t frame = 0;
  s.ice.frame = ++frame;

  // --- the scene, back to front
  g.beginScene();
  g.loadIdentity();
  g.setClearColor({.024f, .040f, .085f, 1});
  g.lookAt(eye, target);
  g.disableParallelLight();
  g.disableEnvironmentLight();
  // The shadow map: seen from the heart of the carousel towards the camera
  // (close to the horses the ice is a blurred corner: neither shadows nor mirror image)
  const bool shadows = shadow_ && lamp_ > .3f && cam.y < 9 && !closeUp;
  s.ice.shadow = nullptr;
  const float mapAz = std::atan2(eye.z, eye.x) + (t >= 54.5f && t < 64 ? -.25f : 0);
  if (shadows) {
    const vec3f o = {0, 3.1f, 0};
    s.map.matrix = mat4f::perspective(68 * PI / 180, (float)MAP_W / MAP_H, 1.6f, 40) * mat4f::lookAt(o, o + polar(1, mapAz, -.42f), {0, 1, 0});
    g.beginDepthMap(s.map);
    g.setDepthMapFlags(0);
    s.ice.shadow = &s.pairMap;
  }

  g.beginLayer(g3::LayerFlags::NO_DEPTH);
  if (sky_) {
    keepAurora(viewAz, halfAz, t);
    if (mirror_) putSky(g, eye, viewAz, halfAz, t, true);
    putSky(g, eye, viewAz, halfAz, t, false);
  }

  lap(SKY);
  g.beginLayer();   // everything once more, upside down under the ice
  const float ground = std::atan2(fwd.y, std::sqrt(1 - fwd.y * fwd.y)) - cam.fov * PI / 360;
  if (mirror_ && ground < 0 && !closeUp) {
    g.pushState();
    g.scale(1, -1, 1);
    g.pushState();
    g.rotate(-turn_, 0, 1, 0);
    putSectors(g, *assets::carouselFarPrim, farSectors_, &bodyFar, true);
    g.setMaterial(pole);
    for (int i = 0; i < HORSES; i++) {   // (not those behind the pillar)
      if (g3::length(polar(RING, turn_ + i * TAU / HORSES, 0) - vec3f{eye.x, 0, eye.z}) > std::sqrt(eye.x * eye.x + eye.z * eye.z) + 1.2f) continue;
      g.putCylinder(polar(RING, i * TAU / HORSES, 2.15f), .05f, 3.4f, 3, 1, false);
    }
    g.popState();
    for (int i = 0; i < HORSES; i++) {
      // (those behind the pillar hardly show, upside down)
      if (!inView(horse_[i].pos + vec3f{0, 1, 0}, 1.6f, true)) continue;
      const float away = g3::length(horse_[i].pos - eye);
      if (horse_[i].aloft ? away > 15 && horse_[i].pos.y < 2 : away > cam.r + 1.6f) continue;
      lightHorse(g, i, flash);
      putHorse(g, i, 2, true);
    }
    g.disableParallelLight();
    g.disableEnvironmentLight();
    g.popState();
    putGlows(g, right, up, eye, t, true);
    putFireworks(g, right, up, true);
    putSparks(g, true);
  }

  lap(MIRROR);
  g.beginLayer();   // the ice: a plane cut off in front of the eye
  if (iceOn_) {
    const float F = 700, cut = Z_NEAR * 2;
    const vec3f sq[4] = {{eye.x - F, 0, eye.z - F}, {eye.x - F, 0, eye.z + F}, {eye.x + F, 0, eye.z + F}, {eye.x + F, 0, eye.z - F}};
    int n = 0;
    for (int i = 0; i < 4; i++) {
      const vec3f &a = sq[i], &b = sq[(i + 1) % 4];
      const float da = g3::dot(a - eye, fwd) - cut, db = g3::dot(b - eye, fwd) - cut;
      if (da >= 0) verts_[n++] = {a, {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE};
      if ((da >= 0) != (db >= 0)) verts_[n++] = {a + (b - a) * (da / (da - db)), {0, 1, 0}, {0, 0}, g3::VERTEX_WHITE};
    }
    g3::VertexBuffer vb = {(uint16_t)n, verts_};
    if (n >= 3) g.putPrimitive({g3::PrimitiveType::TRIANGLE_FAN, 0, (uint16_t)n, &vb, runIndices_, &s.iceMat});
  }

  g.beginLayer();   // the world
  lap(ICE);
  g.pushState();
  g.rotate(-turn_, 0, 1, 0);
  if (body_) {
    if (reach > 13.5f) putSectors(g, *assets::carouselFarPrim, farUpright_, &body, false);
    else if (reach > 7.6f || closeUp) putSectors(g, *assets::carouselMidPrim, midSectors_, &body, false);
    else putSectors(g, *assets::carouselPrim, sectors_, &body, false);
  }
  // brass poles, lit from the lamps of the pillar; the rest of the gold mirrors the night
  g.setMaterial(brass);
  g.enableParallelLight(g3::normalize(vec3f{-right.x * .8f + fwd.x * .5f, -.35f, -right.z * .8f + fwd.z * .5f}), {.95f, .95f, .95f, 1});
  g.enableEnvironmentLight({.34f, .34f, .34f, 1});
  for (int i = 0; i < HORSES; i++) g.putCylinder(polar(RING, i * TAU / HORSES, 2.15f), .048f, 3.4f, 6, 1, false);
  g.disableParallelLight();
  g.disableEnvironmentLight();
  g.setMaterial(gold);
  g.putSphereUV({0, 7.52f, 0}, .27f, 10, 6);
  g.putCone({0, 8.02f, 0}, .11f, 0, .75f, 6, 1, false);
  g.popState();
  lap(CAROUSEL);
  // Horses: the nearest in full detail
  float dist[HORSES];
  for (int i = 0; i < HORSES; i++) dist[i] = g3::length(horse_[i].pos + vec3f{0, 1, 0} - eye);
  for (int i = 0; i < HORSES; i++) {
    int nearer = 0;
    for (int j = 0; j < HORSES; j++) nearer += dist[j] < dist[i] && (!closeUp || inView(horse_[j].pos + vec3f{0, 1, 0}, .8f, false));
    const int lod = closeUp && !nearer ? HERO : nearer < cam.lodNear && dist[i] < 7.5f ? 0 : (dist[i] < (closeUp ? 8.5f : horse_[i].aloft ? 9.6f : 12.5f) ? 1 : 2);
    if (inView(horse_[i].pos + vec3f{0, 1, 0}, 1.6f, false)) {
      lightHorse(g, i, flash);
      putHorse(g, i, lod, false);
    }
    if (shadows) {
      const float a = std::atan2(horse_[i].pos.z, horse_[i].pos.x) - mapAz;
      const vec3f far = {horse_[i].pos.x * 1.5f, 0, horse_[i].pos.z * 1.5f};
      if (std::cos(a) > .7f && dist[i] < 14.5f && horse_[i].pos.y < 2.3f && (inView(horse_[i].pos, 1.6f, false) || inView(far, 2.6f, false))) {
        g.setDepthMapFlags(g3::DepthMapFlags::WRITE | g3::DepthMapFlags::MAP_ONLY);
        putHorse(g, i, 2, false);
        g.setDepthMapFlags(0);
      }
    }
  }
  g.disableParallelLight();
  g.disableEnvironmentLight();
  lap(HORSE);
  putFireworks(g, right, up, false);
  putGlows(g, right, up, eye, t, false);
  putSparks(g, false);
  lap(EFFECTS);
  if (snowOn_) putSnow(g, eye, fwd, clock_);
  g.endScene();
  lap(SNOW);

  s.blurred = dofOn_ && cam.focus > 0;
  if (s.blurred) {
    s.dof.focus = cam.focus;
    s.dof.aperture = 2.1f;
    s.dof.zone = 0.20f;
    s.dof.prepare();
  }
  g.beginRender();
  s.pairMap = s.map;
  for (int k = 0; k < 4; k++) s.pairMap.screenToMap[k] *= 2;
  s.rendering = true;
  lap(SORT);
  timed_++;

  // --- what is written over it
  s.t = t;
  s.fade = 1 - smooth(0, 3.0f, t) * (1 - smooth(91.3f, 92.8f, t));
  s.logo = smooth(2.6f, 5.0f, t) * (1 - smooth(11.2f, 12.6f, t)) + smooth(GIANT + .15f, GIANT + 1.3f, t);
  int c = 0;
  for (int i = 0; i < SHOT_COUNT; i++) if (t >= SHOTS[i].at) c = i;
  s.captionIndex = c;
  s.caption = SHOTS[c].title[0] ? smooth(.6f, 1.6f, t - SHOTS[c].at) * (1 - smooth(5.6f, 6.8f, t - SHOTS[c].at)) : 0;
  s.fps = (int)(fps_ + .5f);
  s.number = ++pictures_;
  s.edgesKept = s.blurred && lastBlurred_ && lastShot_ == c;
  lastBlurred_ = s.blurred, lastShot_ = c;
}

void Show::update(float time, float dt) {
  Scene &s = scene_[built_ = 1 - shown_];
  if (s.rendering) {
    s.g3d.endRender();
    s.triangles = s.g3d.getStats().triCount;
  }
  dt = std::clamp(dt, 0.0f, 0.1f);
  if (hold_) dt = 0;
  (void)time;
  clock_ += dt;
  if (seekTo_ >= 0) {
    start_ = clock_ - seekTo_;
    seekTo_ = -1;
    for (Spark &q : sparks_) q.life = 0;
  }
  float t = clock_ - start_;
  if (t >= LENGTH) {
    start_ = clock_, t = 0;
    for (Spark &q : sparks_) q.life = 0;
  }
  build(s, t, dt);
}

void Show::printStats() {
  const Scene &s = scene_[1 - shown_];
  const g3::Stats st = s.g3d.getStats();
  std::printf("show: t %.1f, %.1f fps, tris %d (map %d, dropped %d), bytes %u / %u, spans %d / %d (dropped %d), layers -%d, shaders -%d\n",
              (double)s.t, (double)fps_, st.triCount, st.depthMapTriangles, st.triDropped, (unsigned)st.triBytes,
              (unsigned)st.triBytesTotal, st.spanPeak, st.spanCapacity, st.spanDropped, st.layersDropped, st.shadersDropped);
  static const char *const NAMES[STAGES] = {"place", "sky", "mirror", "ice", "carousel", "horses", "effects", "snow", "sort"};
  const uint32_t n = timed_ > 0 ? (uint32_t)timed_ : 1;
  std::printf("  us:");
  for (int i = 0; i < STAGES; i++) std::printf(" %s %u", NAMES[i], (unsigned)(stageUs_[i] / n)), stageUs_[i] = 0;
  std::printf(" | draw %u %u\n", (unsigned)(drawUs_[0] / n), (unsigned)(drawUs_[1] / n));
  if (dofUs_[1][0]) {
    std::printf("  depth of field: render %u, rows beside %u, blur %u\n", (unsigned)((dofUs_[0][0] + dofUs_[1][0]) / n), (unsigned)((dofUs_[0][1] + dofUs_[1][1]) / n), (unsigned)((dofUs_[0][2] + dofUs_[1][2]) / n));
    std::memset(dofUs_, 0, sizeof dofUs_);
  }
  drawUs_[0] = drawUs_[1] = 0, timed_ = 0;
}

// ---------------------------------------------------------------------------
// Drawing: on both cores at once, only reading the scene

void Show::draw(g2::Graphics2D &g, int y, int rows, int core) {
  const uint32_t t0 = nowUs();
  Scene &s = scene_[shown_];
  if (!s.rendering) {
    g.clear(g2::Colors::BLACK);
    return;
  }
  if (s.fade >= 1) {
    g.clear(g2::Colors::BLACK);
  } else if (s.blurred) {
    drawBlurred(s, g, y, rows, core);
  } else {
    s.g3d.render(core, 0, (int16_t)y, (int16_t)w_, (int16_t)rows, g.target(), 0, 0);
  }
  if (text_) drawOverlay(s, g, y, rows);
  drawUs_[core & 1] += nowUs() - t0;
}

void Show::drawBlurred(Scene &s, g2::Graphics2D &g, int y, int n, int core) {
  const g2::Surface &target = g.target();
  const int m = s.dof.margin();
  uint16_t *const margins = margins_[core];
  const g2::Surface ms = g2::makeSurface(target.format, w_, 2 * m, margins);
  g3::DepthOutput out;
  out.pixels = depth_[core], out.stride = w_;
  out.y = (int16_t)y, out.rows = (int16_t)n, out.scale = DEPTH_SCALE;
  const uint32_t t0 = nowUs();
  s.g3d.render(core, 0, (int16_t)y, (int16_t)w_, (int16_t)n, target, 0, 0, &out);
  const uint32_t t1 = nowUs();
  auto marginRow = [&](int i) { return margins + (size_t)(i < m ? i : i - n) * w_; };
  // Of the rows beside the strip three are read: 4 and 2 above it, the first
  // below. They come from the picture before (rendering single rows costs a
  // walk over the whole scene each), after a cut from this one.
  const int readRows = s.dof.readRows(n), strip = y / app::STRIP_ROWS;
  const size_t rowBytes = (size_t)w_ * 2;
  auto edge = [&](int picture, int st, int k) { return edges_[picture & 1] + (size_t)(st * EDGE_ROWS + k) * w_; };
  const bool kept = s.edgesKept && edgesOf_[(s.number - 1) & 1] == s.number - 1;
  edgesOf_[s.number & 1] = s.number;
  for (int k = 0; k < EDGE_ROWS; k++) {
    const int row = k == 0 ? 0 : n - 6 + 2 * k;   // 0, n - 4, n - 2
    if (row >= 0) std::memcpy(edge(s.number, strip, k), target.linePtr(row), rowBytes);
  }
  for (int i = 0; i < readRows; i += 2) {
    const int sy = y - m + i;
    if ((i >= m && i < m + n) || sy < 0 || sy >= h_) continue;
    if (kept && (i < m || i == m + n)) {
      const uint16_t *from = i < m ? edge(s.number - 1, strip - 1, 1 + i / 2) : edge(s.number - 1, strip + 1, 0);
      std::memcpy(marginRow(i), from, rowBytes);
      continue;
    }
    s.g3d.render(core, 0, (int16_t)sy, (int16_t)w_, 1, ms, 0, (int16_t)(i < m ? i : i - n));
  }
  const uint32_t t2 = nowUs();
  uint16_t *rows[2 * 8 + app::STRIP_ROWS];
  for (int i = 0; i < n + 2 * m; i++) {
    int k = std::min(h_ - 1, std::max(0, y - m + i)) - (y - m);
    const bool margin = k < m || k >= m + n;
    if (margin && (k & 1)) k += k < m ? 1 : -1;
    if (k >= m + n && k >= readRows) k = std::max(m + n - 1, (readRows - 1) & ~1);
    rows[i] = (k >= m && k < m + n) ? (uint16_t *)target.linePtr(k - m) : marginRow(k);
  }
  blur::run(s.dof, rows, w_, n, depth_[core], dofWork_[core]);
  dofUs_[core][0] += t1 - t0, dofUs_[core][1] += t2 - t1, dofUs_[core][2] += nowUs() - t2;
}

void Show::drawOverlay(const Scene &s, g2::Graphics2D &g, int y, int rows) {
  using g2::Colors::BLACK;
  if (s.fade > 0 && s.fade < 1) {
    g.setBlend(g2::BlendMode::ALPHA, (int)(s.fade * 255));
    g.fillRect(0, y, w_, rows, BLACK);
  }
  const int bottom = y + rows;
  g.setTextAlign(g2::TextAlign::CENTER);
  if (s.logo > 0.01f && y < LOGO_Y + LOGO_ROWS && bottom > LOGO_Y) drawLogo(g.target(), y, rows, s.logo);
  if (s.caption > 0.01f && bottom > h_ - CAPTION_ROWS) {
    g.setBlend(g2::BlendMode::ALPHA, (int)(s.caption * 255));
    g.drawImage(caption_[s.captionIndex], 0, h_ - CAPTION_ROWS);
  }
  if (y < 28 && s.fade < .5f && s.logo < .01f) {
    char line[48];
    std::snprintf(line, sizeof line, "%d fps   %d triangles", s.fps, s.triangles);
    g.setTextAlign(g2::TextAlign::RIGHT);
    g.setBlend(g2::BlendMode::ALPHA, 150);
    g.setFont(assets::fontSmall);
    g.setTextColor(g2::makeColor(220, 226, 238));
    g.drawString(w_ - 14, 8, line);
  }
  g.setBlend(g2::BlendMode::ALPHA, 255);
}
}  // namespace show
