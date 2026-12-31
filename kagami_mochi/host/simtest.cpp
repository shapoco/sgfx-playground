// The parts without a picture: do they rest, hold together, come apart?
//   simtest rest | hold | play GEE HERTZ SEEDS
// Built by ../test.sh
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "sim.hpp"

using namespace kagami;
namespace {
Sim sim;
Motion still(float roll = 0, float pitch = 0) {
  return {{std::sin(roll) * std::cos(pitch), std::cos(roll) * std::cos(pitch), std::sin(pitch)}, {0, 0, 0}};
}
float deepest() {
  float d = 0;
  for (int k = 0; k < KINDS; k++) {
    const vec3f p = sim.pose(k).at;
    const float r = k == SANPO ? 2.0f : (k == CAKE1 ? 1.4f : (k == CAKE2 ? 1.15f : 1.6f));
    d = std::max({d, std::fabs(p.x) + r - HALF, std::fabs(p.y) + r - HALF, p.z + r, -DEPTH - p.z + r});
  }
  return d;
}
int run(float s, const Motion &m) {
  int hits = 0;
  for (int i = 0; i < (int)(s / Sim::STEP); i++) {
    sim.step(m);
    for (int e = 0; e < sim.eventCount; e++) hits += sim.events[e].type <= Event::HIT_PART;
    sim.eventCount = 0;
  }
  return hits;
}
}  // namespace

int main(int argc, char **argv) {
  const std::string what = argc > 1 ? argv[1] : "rest";
  if (what == "rest") {
    float worst = 0, deep = 0;
    int noise = 0;
    for (int seed = 1; seed <= 60; seed++) {
      sim.reset(seed);
      const Motion m = still((float)(seed % 7) * 0.9f, (float)(seed % 5) * 0.3f);
      run(8, m);
      deep = std::max(deep, deepest());
      const vec3f a = sim.pose(0).at, b = sim.pose(1).at;
      noise += run(2, m);
      worst = std::max({worst, len(sim.pose(0).at - a), len(sim.pose(1).at - b)});
      if (len(sim.pose(0).at - a) > 0.1f || deepest() > 0.1f) std::printf("seed %d: moved %.3f %.3f deep %.2f\n", seed, len(sim.pose(0).at - a), len(sim.pose(1).at - b), deepest());
    }
    std::printf("rest: moved at most %.3f cm in 2 s, %d sounds, %.2f cm too deep\n", worst, noise, deep);
  } else if (what == "hold") {
    // Falls it has to stand, turned over in its box
    for (int wrong = 0; wrong < 2; wrong++) {
      sim.assemble(wrong, {{0, -7.2f, -6.5f}, Quat{}});
      std::printf("order %d: complete %d\n", wrong, sim.complete());
      run(2, still());
      for (int i = 0; i < 12; i++) {
        sim.worstLoad = 0;
        const float r = (i % 2 ? 3.14159f : 1.5708f) * (float)(i + 1);
        const int hits = run(1.5f, still(r));
        std::printf("  turned: load %.0f joints %d hits %d deep %.2f\n", sim.worstLoad, sim.joints(), hits, deepest());
      }
    }
  } else {
    const float gee = (float)std::atof(argc > 2 ? argv[2] : "2"), hz = (float)std::atof(argc > 3 ? argv[3] : "3");
    const int seeds = std::atoi(argc > 4 ? argv[4] : "100");
    std::map<std::string, int> ends;
    int done = 0, snaps = 0, breaks = 0, ruin = 0;
    float sum = 0, held = 0, deep = 0;
    long steps = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int seed = 1; seed <= seeds; seed++) {
      sim.reset(seed);
      Random r;
      r.s = seed * 7919;
      vec3f way = {1, 0, 0};
      float t = 0, completed = -1, phase = 0;
      for (; t < 60; t += Sim::STEP) {
        // Shaken for 1.2 s, then held still for 0.8 s; every time another way
        const float in = std::fmod(t, 2.0f);
        if (in < Sim::STEP) way = unit(vec3f{r(-1, 1), r(-1, 1), r(-.5f, .5f)});
        Motion m = still();
        phase += Sim::STEP * hz * 6.28318f;
        if (in < 1.2f) m.accel = m.accel + way * (gee * std::sin(phase));
        sim.step(m), steps++;
        deep = std::max(deep, deepest());
        for (int e = 0; e < sim.eventCount; e++) {
          snaps += sim.events[e].type == Event::SNAP, breaks += sim.events[e].type == Event::BREAK;
          if (sim.events[e].type == Event::COMPLETE && completed < 0) completed = t;
          if (sim.events[e].type == Event::RUIN) ruin++, held += t - completed;
        }
        sim.eventCount = 0;
        if (completed >= 0 && (t > completed + 20 || !sim.complete())) break;
      }
      char c[8];
      sim.chain(c);
      ends[completed >= 0 ? "done" : std::string(c) + "/" + std::to_string(sim.joints())]++;
      if (completed >= 0) done++, sum += completed;
    }
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    std::printf("shake %.1f g %.1f Hz: done %d of %d in 60 s, mean %.1f s; %d snaps %d breaks; %d ruined after %.1f s; deep %.2f; %.2f us a step\n", gee, hz, done, seeds,
                done ? sum / (float)done : 0, snaps, breaks, ruin, ruin ? held / (float)ruin : 0, deep, us / (double)steps);
    for (auto &e : ends) std::printf("  %s %d", e.first.c_str(), e.second);
    std::printf("\n");
  }
}
