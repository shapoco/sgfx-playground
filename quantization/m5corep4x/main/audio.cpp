// The loudspeaker of the M5Stack board, by M5Unified

#include "audio.hpp"

#include <cstdint>
#include <cstdio>

#include <M5Unified.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "music.hpp"

extern const uint8_t bgmStart[] asm("_binary_bgm_adpcm_start");
extern const uint8_t bgmEnd[] asm("_binary_bgm_adpcm_end");

namespace audio {
namespace {

constexpr int N = 512;          // samples at a time
constexpr int CHANNEL = 0;
constexpr float LATENCY = 0.11f;  // the two buffers that wait and the DMA, about

void task(void *) {
  static int16_t buffer[3][N];  // one plays, one waits, one is filled
  for (int i = 0;; i = (i + 1) % 3) {
    music::read(buffer[i], N, LATENCY);
    while (M5.Speaker.isPlaying(CHANNEL) >= 2) vTaskDelay(pdMS_TO_TICKS(4));
    M5.Speaker.playRaw(buffer[i], N, music::RATE, false, 1, CHANNEL, false);
  }
}

}  // namespace

void start() {
  music::open(bgmStart, (size_t)(bgmEnd - bgmStart));
  if (!M5.Speaker.begin()) {
    std::printf("audio: no speaker\n");
    return;
  }
  M5.Speaker.setVolume(110);
  // Above the tasks that draw (5): it needs little, but in time
  if (xTaskCreatePinnedToCore(task, "music", 3072, nullptr, 7, nullptr, 0) != pdPASS) std::printf("audio: no task\n");
}

}  // namespace audio
