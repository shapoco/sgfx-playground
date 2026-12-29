// The loudspeaker of the M5Stack board, by M5Unified

#include "audio.hpp"

#include <cstdint>
#include <cstdio>

#include <M5Unified.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "actors.hpp"

namespace audio {
namespace {

constexpr int N = 384;          // samples at a time (24 ms: a blow must be heard when it is seen)
constexpr int CHANNEL = 0;

void task(void *) {
  static int16_t buffer[3][N];  // one plays, one waits, one is filled
  for (int i = 0;; i = (i + 1) % 3) {
    vigil::sfx::mix(buffer[i], N);
    while (M5.Speaker.isPlaying(CHANNEL) >= 2) vTaskDelay(pdMS_TO_TICKS(4));
    M5.Speaker.playRaw(buffer[i], N, vigil::sfx::RATE, false, 1, CHANNEL, false);
  }
}

}  // namespace

void start() {
  if (!M5.Speaker.begin()) {
    std::printf("audio: no speaker\n");
    return;
  }
  M5.Speaker.setVolume(110);
  // Above the tasks that draw (5): it needs little, but in time
  if (xTaskCreatePinnedToCore(task, "sound", 3072, nullptr, 7, nullptr, 0) != pdPASS) std::printf("audio: no task\n");
}

}  // namespace audio
