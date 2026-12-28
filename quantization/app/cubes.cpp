#include "cubes.hpp"

namespace demo {

const g3::Material PLAIN = {{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                            g3::MaterialFlags::VERTEX_COLOR};

bool Quads::init(Pool &pool) {
  v_ = pool.take<g3::Vertex>(MAX * 4);
  index_ = pool.take<uint16_t>(MAX * 6);
  if (!v_ || !index_) return false;
  static const uint8_t Q[6] = {0, 1, 2, 0, 2, 3};
  for (int i = 0; i < MAX * 6; i++) index_[i] = (uint16_t)(i / 6 * 4 + Q[i % 6]);
  return true;
}

void Quads::flush() {
  if (!n_) return;
  const g3::VertexBuffer vb = {(uint16_t)(n_ * 4), v_};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n_ * 6), &vb, index_, nullptr};
  g_->putPrimitive(p);
  n_ = 0;
}

void Quads::box(const vec3f &m, const vec3f &h, uint32_t mask, const g2::Color *c) {
  mask &= facing(m, h);
  const float x0 = m.x - h.x, x1 = m.x + h.x, y0 = m.y - h.y, y1 = m.y + h.y, z0 = m.z - h.z, z1 = m.z + h.z;
  if (mask & 1) put({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, c[0]);
  if (mask & 2) put({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, c[1]);
  if (mask & 4) put({x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}, c[2]);
  if (mask & 8) put({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, c[3]);
  if (mask & 16) put({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, c[4]);
  if (mask & 32) put({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, c[5]);
}

}  // namespace demo
