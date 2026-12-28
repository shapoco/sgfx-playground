// The loudspeaker of the Cheap Yellow Display: the DAC on GPIO 26, 8 bits,
// fed by DMA. GPIO 25, the other DAC, is the clock of the touch controller.

#include "audio.hpp"

#include <cstdint>
#include <cstdio>

#include <driver/dac_continuous.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "dac8.hpp"
#include "music.hpp"

extern const uint8_t bgmStart[] asm("_binary_bgm_adpcm_start");
extern const uint8_t bgmEnd[] asm("_binary_bgm_adpcm_end");

namespace audio {
namespace {

constexpr int N = 128;     // samples of the music at a time
constexpr int UP = Dac8::UP;
constexpr int BUFFERS = 4;  // of the DMA, of N * UP samples

dac_continuous_handle_t dac;

void task(void *) {
  static int16_t in[N];
  static uint8_t out[N * UP];
  static Dac8 dac8;
  for (;;) {
    music::read(in, N, (float)(BUFFERS * N) / music::RATE);
    for (int i = 0; i < N; i++) dac8.put(in[i], out + i * UP);
    size_t loaded = 0;
    dac_continuous_write(dac, out, sizeof(out), &loaded, -1);
  }
}

}  // namespace

void start() {
  music::open(bgmStart, (size_t)(bgmEnd - bgmStart));
  dac_continuous_config_t cfg = {};
  cfg.chan_mask = DAC_CHANNEL_MASK_CH1;  // GPIO 26
  cfg.desc_num = BUFFERS;
  cfg.buf_size = N * UP * 2;  // (the DMA takes 16 bits per sample)
  cfg.freq_hz = music::RATE * UP;
  cfg.clk_src = DAC_DIGI_CLK_SRC_DEFAULT;
  if (dac_continuous_new_channels(&cfg, &dac) != ESP_OK || dac_continuous_enable(dac) != ESP_OK) {
    std::printf("audio: no DAC\n");
    return;
  }
  // Above the tasks that draw (5): it needs little, but in time
  if (xTaskCreatePinnedToCore(task, "music", 2560, nullptr, 7, nullptr, 0) != pdPASS) std::printf("audio: no task\n");
}

}  // namespace audio
