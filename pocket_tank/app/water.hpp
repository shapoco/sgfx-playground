#ifndef POCKET_TANK_WATER_HPP
#define POCKET_TANK_WATER_HPP

// From the level set to triangles (surface nets), with the refracted or
// reflected line of sight worked out per vertex, and the light the surface
// gathers on the walls.

#include <algorithm>

#include "optics.hpp"
#include "sim.hpp"

namespace tank {

// The way of light from the medium of n1 into that of n2; `normal` against
// `way`. Returns the share that is mirrored (1: all of it, `out` unchanged)
inline float refract(const vec3f &way, const vec3f &normal, float ratio, vec3f &out) {
  const float c = lim(-dot(way, normal), 0.0f, 1.0f);
  const float s2 = ratio * ratio * (1 - c * c);
  if (s2 >= 1) return 1;
  const float t = root(1 - s2);
  out = way * ratio + normal * (ratio * c - t);
  const float x = 1 - (ratio > 1 ? t : c), x2 = x * x;  // Schlick, on the side of the air
  return 0.02f + 0.98f * x2 * x2 * x;
}

template <class S, int MAX_VERTICES, int MAX_TRIANGLES>
struct Water {
  static constexpr int X = S::NX + 1, Y = S::NY + 1, Z = S::NZ + 1;
  int16_t id[Z][Y][X];
  vec3f at[MAX_VERTICES], normal[MAX_VERTICES];
  // Between two dry and wet samples: the corners on the side of -x and of +x
  // (in a quad across an edge along x: of -y and +y)
  struct Quad {
    uint16_t l0, l1, r0, r1;
  };
  struct Side {
    g3::Vertex exact[MAX_VERTICES], quick[MAX_VERTICES];
    int8_t wall[MAX_VERTICES];
    uint16_t index[MAX_TRIANGLES * 3];  // exact ones from the start, quick ones from the end
    int exacts, quicks;
    void add(int a, int b, int c) {
      const bool same = wall[a] < WALLS && wall[a] == wall[b] && wall[a] == wall[c];
      uint16_t *const o = same ? index + MAX_TRIANGLES * 3 - 3 - quicks : index + exacts;
      (same ? quicks : exacts) += 3;
      o[0] = (uint16_t)a, o[1] = (uint16_t)b, o[2] = (uint16_t)c;
    }
  } side;
  Quad quads[3][MAX_TRIANGLES / 3];  // by the axis of the edge
  static constexpr int PANES = S::NY * 8;  // (neighbors are joined along a row)
  g3::Vertex pane[4 * PANES];
  uint16_t paneIndex[6 * PANES];
  int vertices, triangles, quadCount[3], paneVertices, paneIndices;
  bool full;

  void build(const S &sim, const Size &size) {
    const vec3f cell = {2 * size.x / S::NX, 2 * size.y / S::NY, size.z / S::NZ};
    const vec3f back = {inv(cell.x), inv(cell.y), inv(cell.z)};
    vertices = triangles = quadCount[0] = quadCount[1] = quadCount[2] = 0, full = false;
    for (int k = 0; k < Z; k++)
      for (int j = 0; j < Y; j++)
        for (int i = 0; i < X; i++) {
          const float *c = sim.phi + S::at(i, j, k);
          const float v[8] = {c[0], c[1], c[S::DY], c[S::DY + 1], c[S::DZ], c[S::DZ + 1], c[S::DZ + S::DY], c[S::DZ + S::DY + 1]};
          int in = 0;
          for (int m = 0; m < 8; m++) in |= (v[m] > 0) << m;
          if (in == 0 || in == 255 || vertices == MAX_VERTICES) {
            full |= in != 0 && in != 255;
            id[k][j][i] = -1;
            continue;
          }
          float x = 0, y = 0, z = 0;
          int n = 0;
          for (int m = 0; m < 8; m++) {
            for (int d = 1; d < 8; d <<= 1) {
              if ((m & d) || !((in >> m ^ in >> (m | d)) & 1)) continue;
              const float t = v[m] * inv(v[m] - v[m | d]);
              x += (m & 1) ? 1.0f : (d == 1 ? t : 0), y += (m & 2) ? 1.0f : (d == 2 ? t : 0), z += (m & 4) ? 1.0f : (d == 4 ? t : 0);
              n++;
            }
          }
          const float share = inv((float)n);
          x *= share, y *= share, z *= share;
          at[vertices] = {((float)i + x - 0.5f) * cell.x - size.x + 0.0f, ((float)j + y - 0.5f) * cell.y - size.y, ((float)k + z - 0.5f) * cell.z - size.z};
          // The slope of the level set, over a wider stretch than one cell:
          // the light shows every unevenness of the normals
          const float gx = i + x, gy = j + y, gz = k + z;
          auto phi = [&](float a, float b, float e) {
            return S::sample(sim.phi, lim(a, 0.0f, S::NX + 0.999f), lim(b, 0.0f, S::NY + 0.999f), lim(e, 0.0f, S::NZ + 0.999f));
          };
          const vec3f g = {(phi(gx - 1, gy, gz) - phi(gx + 1, gy, gz)) * back.x, (phi(gx, gy - 1, gz) - phi(gx, gy + 1, gz)) * back.y,
                           (phi(gx, gy, gz - 1) - phi(gx, gy, gz + 1)) * back.z};
          normal[vertices] = unit(g);
          id[k][j][i] = (int16_t)vertices++;
        }
    // A quad across every edge between a wet and a dry sample
    auto quad = [&](int axis, int l0, int l1, int r0, int r1, bool flip) {
      if ((l0 | l1 | r0 | r1) < 0) return;
      if (triangles + 2 > MAX_TRIANGLES || quadCount[axis] == MAX_TRIANGLES / 3) {
        full = true;
        return;
      }
      if (flip) std::swap(l0, l1), std::swap(r0, r1);
      quads[axis][quadCount[axis]++] = {(uint16_t)l0, (uint16_t)l1, (uint16_t)r0, (uint16_t)r1};
      triangles += 2;
    };
    for (int k = 1; k <= S::NZ; k++)
      for (int j = 1; j <= S::NY; j++)
        for (int i = 1; i <= S::NX; i++) {
          const float *c = sim.phi + S::at(i, j, k);
          const bool w = c[0] > 0;
          if (i < S::NX && w != (c[1] > 0)) quad(0, id[k - 1][j - 1][i], id[k][j - 1][i], id[k - 1][j][i], id[k][j][i], !w);
          if (j < S::NY && w != (c[S::DY] > 0)) quad(1, id[k][j][i - 1], id[k - 1][j][i - 1], id[k][j][i], id[k - 1][j][i], !w);
          if (k < S::NZ && w != (c[S::DZ] > 0)) quad(2, id[k][j - 1][i - 1], id[k][j][i - 1], id[k][j - 1][i], id[k][j][i], !w);
        }
    // Where the water touches the glass
    paneVertices = paneIndices = 0;
    for (int j = 1; j <= S::NY; j++)
      for (int i = 1; i <= S::NX; i++) {
        if (sim.phi[S::at(i, j, S::NZ)] <= 0) continue;
        if (paneVertices == 4 * PANES) {
          full = true;
          continue;
        }
        const int from = i;
        auto plain = [&](int e) { return id[Z - 1][j - 1][e] < 0 && id[Z - 1][j][e] < 0; };
        while (i < S::NX && plain(i) && sim.phi[S::at(i + 1, j, S::NZ)] > 0) i++;
        g3::Vertex *v = pane + paneVertices;
        const int ci[4] = {from - 1, i, i, from - 1}, cj[4] = {j - 1, j - 1, j, j};
        for (int m = 0; m < 4; m++) {
          const int n = id[Z - 1][cj[m]][ci[m]];
          v[m] = {};
          v[m].position = n >= 0 ? at[n] : vec3f{(float)ci[m] * cell.x - size.x, (float)cj[m] * cell.y - size.y, 0};
          v[m].position.z = 0;
          v[m].normal = {0, 0, 1}, v[m].color = g2::Colors::WHITE;
        }
        static constexpr uint8_t ORDER[6] = {0, 1, 2, 0, 2, 3};
        for (int m : ORDER) paneIndex[paneIndices++] = (uint16_t)(paneVertices + m);
        paneVertices += 4;
      }
  }

  // The line of sight at every vertex of the surface as seen from the air, or
  // from `below`, through the glass and the water: fills `side`
  void look(const S &sim, const Uniforms &u, const vec3f &toLamp, bool below) {
    const Size &s = u.size;
    auto pack = [](g3::Vertex &v, const vec3f &way, float keep, float add) {
      v.uv = {way.x * DIR_UNIT, way.y * DIR_UNIT};
      v.color = packed(way.z * 0.5f + 0.5f, keep, add);
    };
    static bool dry[MAX_VERTICES];
    for (int i = 0; i < vertices; i++) {
      const vec3f p = at[i], n = normal[i];
      if (!below) {  // from the air
        g3::Vertex &v = side.exact[i];
        v.position = p, v.normal = n;
        const vec3f way = unit(p - u.eye);
        vec3f in = way;
        const float mirrored = std::min(refract(way, n, 1 / WATER, in), 0.9f);
        const vec3f out = g3::reflect(way, n);
        // (just off the surface, so that the line does not start in a wall)
        const Hit h = trace(u, p * 0.999f, out);
        const float other = h.wall == GLASS ? roomTowards(unit(out), toLamp) : 0.75f * h.light;
        pack(v, in, 1 - mirrored, mirrored * other);
        const Hit to = trace(u, p * 0.999f, in);
        side.wall[i] = (int8_t)to.wall, side.quick[i] = v;
        quickVertex(side.quick[i], to, 1 - mirrored, mirrored * other);
      }
      else {  // from the water, through the glass
        g3::Vertex &v = side.exact[i];
        float before;
        const vec3f g = throughGlass(u, p, before);
        v.position = u.eye + (g - u.eye) * ((u.eye.z - before) * inv(u.eye.z));
        v.normal = n;
        vec3f way = g - u.eye;
        const float across = way.x * way.x + way.y * way.y;
        way.z = -root(WATER * WATER * (across + way.z * way.z) - across);
        way = unit(way);
        vec3f out = way;
        const float mirrored = refract(way, n * -1.0f, WATER, out);
        if (mirrored > 0.5f) out = g3::reflect(way, n);
        pack(v, out, 0.97f, 0);
        const Hit to = trace(u, p * 0.999f, out);
        side.wall[i] = (int8_t)to.wall, side.quick[i] = v;
        quickVertex(side.quick[i], to, 0.97f, 0);
        const float gx = (g.x + s.x) * ((float)S::NX / (2 * s.x)) + 0.5f, gy = (g.y + s.y) * ((float)S::NY / (2 * s.y)) + 0.5f;
        dry[i] = S::sample(sim.phi, lim(gx, 0.5f, S::NX + 0.5f), lim(gy, 0.5f, S::NY + 0.5f), S::NZ) < -0.15f;
      }
    }
    // What appears beside the water on the glass is not seen through it
    side.exacts = side.quicks = 0;
    for (int axis = 0; axis < 3; axis++)
      for (int i = 0; i < quadCount[axis]; i++) {
        const Quad &q = quads[axis][i];
        if (!below) side.add(q.l0, q.r0, q.r1), side.add(q.l0, q.r1, q.l1);
        else if (!(dry[q.l0] || dry[q.l1] || dry[q.r0] || dry[q.r1])) side.add(q.l0, q.r1, q.r0), side.add(q.l0, q.l1, q.r1);
      }
  }

  // The light on the walls: that of the lamp is gathered or spread by the
  // curved surface. Every quad carries its light to where its corners send it.
  // `memory`: LIGHT_BYTES to work in
  static constexpr size_t LIGHT_BYTES = 2 * WALLS * MAP * MAP * sizeof(float);
  template <class D>
  void lightWalls(const LightMap &base, LightMap &out, const Uniforms &u, const vec3f &toLamp, const D &duck, bool withDuck, void *memory) {
    auto *hits = (float(*)[MAP][MAP])memory, *weights = hits + WALLS;
    std::memset(memory, 0, LIGHT_BYTES);
    const vec3f down = toLamp * -1.0f;
    static Hit to[MAX_VERTICES];
    for (int i = 0; i < vertices; i++) {
      to[i].wall = -1;
      if (dot(down, normal[i]) > -0.08f) continue;
      vec3f in;
      if (refract(down, normal[i], 1 / WATER, in) < 1) to[i] = trace(u, at[i] * 0.999f, in);
    }
    for (int axis = 0; axis < 3; axis++) for (int i = 0; i < quadCount[axis]; i++) {
      const Quad &q = quads[axis][i];
      const int a = q.l0, b = q.r0, c = q.r1, d = q.l1;
      const int wall = to[a].wall;
      if (wall < 0 || wall >= WALLS || to[b].wall != wall || to[c].wall != wall || to[d].wall != wall) continue;
      // The width of the bundle of light before and after, across its way
      const vec3f across = cross(at[c] - at[a], at[d] - at[b]);
      const float before = std::fabs(dot(across, down));
      const bool zx = wall == LEFT || wall == RIGHT, xz = wall == BOTTOM || wall == TOP;
      const float sa = zx ? inv(u.invTileZ) : inv(u.invTileX), sb = xz ? inv(u.invTileZ) : inv(u.invTileY);
      const float slant = std::fabs(zx ? down.x : (xz ? down.y : down.z));
      const float after = std::fabs((to[c].a - to[a].a) * (to[d].b - to[b].b) - (to[d].a - to[b].a) * (to[c].b - to[a].b)) * sa * sb * slant;
      const float gain = std::min(before * inv(after + 0.1f * before + 1e-6f) * 1.1f, 5.0f);
      const float ka = zx ? u.mapZ : u.mapX, kb = xz ? u.mapZ : u.mapY;
      for (int m = 0; m < 9; m++) {
        const float s = (float)(m % 3) * (1 / 3.0f) + 1 / 6.0f, t = (float)(m / 3) * (1 / 3.0f) + 1 / 6.0f;
        const float wa = (1 - s) * (1 - t), wb = s * (1 - t), wc = s * t, wd = (1 - s) * t;
        const float x = lim((to[a].a * wa + to[b].a * wb + to[c].a * wc + to[d].a * wd) * ka - 0.5f, 0, MAP - 1.001f);
        const float y = lim((to[a].b * wa + to[b].b * wb + to[c].b * wc + to[d].b * wd) * kb - 0.5f, 0, MAP - 1.001f);
        const int xi = (int)x, yi = (int)y;
        const float fx = x - (float)xi, fy = y - (float)yi;
        float *h = &hits[wall][yi][xi], *w = &weights[wall][yi][xi];
        const float k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
        h[0] += gain * k[0], h[1] += gain * k[1], h[MAP] += gain * k[2], h[MAP + 1] += gain * k[3];
        w[0] += k[0], w[1] += k[1], w[MAP] += k[2], w[MAP + 1] += k[3];
      }
    }
    for (int w = 0; w < WALLS; w++)
      for (int j = 0; j < MAP; j++)
        for (int i = 0; i < MAP; i++) {
          const float k = weights[w][j][i], more = (hits[w][j][i] - k) * inv(k + 0.5f);
          float light = base.v[w][j][i] * (1 + CAUSTICS * lim(more, -0.8f, 3.0f));
          // (the shadow lies where the lamp could shine: not on the walls it is behind)
          if (withDuck && (w == BACK || w == BOTTOM || w == RIGHT)) light *= 1 - SHADOW * (1 - duck.shadow(onWall(u.size, w, ((float)i + 0.5f) / MAP, ((float)j + 0.5f) / MAP), toLamp));
          out.v[w][j][i] = light;
        }
  }
  static constexpr float CAUSTICS = 0.45f, SHADOW = 0.5f;
};

}  // namespace tank

#endif
