#ifndef BOARD_PANEL_SPI_HPP
#define BOARD_PANEL_SPI_HPP

// The panel of the CYD (ILI9341, or the ST7789 of the CYD2USB; 240 x 320,
// upright), written strip by strip by the DMA of spi_master from a ring of
// short strips (queue(), a shapoco::gfx2d::StripQueue): the cores draw ahead
// of the transfer and the queue sends the strips in the order of their rows.
// Orientation, inversion and color order differ between units: the
// calibration (touch_calib.hpp) finds them out. The picture may be turned a
// quarter (setLandscape(): 320 x 240, the upright picture's top on the
// left). Board glue: an application does not need to change this file.
// After ShapoGFX 1.26.0's example/cyd/components/cyd_board/panel_spi.hpp.

#include <driver/spi_master.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdint>

#include "shapoco/gfx2d/strip_queue.hpp"

namespace board {

class Panel {
 public:
  static constexpr int WIDTH = 240, HEIGHT = 320;  // upright

  // The ring of queue(): `strips` (2 or more) buffers of `stripH` rows each,
  // one block of DMA-capable RAM; false when it does not fit. `landscape`
  // makes them wide enough for setLandscape(). Starts upright with the
  // settings of the common CYD: MADCTL_BASE, not inverted, BGR.
  bool init(int stripH, bool landscape, int strips);

  // Turn the picture a quarter: rows of 320 pixels, 240 of them
  void setLandscape(bool on);
  int width() const { return landscape_ ? HEIGHT : WIDTH; }
  int height() const { return landscape_ ? WIDTH : HEIGHT; }

  // Mirrored against the base orientation (MX and MY of MADCTL)
  void setOrientation(bool flipX, bool flipY);
  bool flipX() const { return flipX_; }
  bool flipY() const { return flipY_; }
  // Inversion (INVON) and the BGR bit of MADCTL
  void setColorMode(bool invert, bool bgr);
  bool inverted() const { return invert_; }
  bool bgr() const { return bgr_; }

  // The ring of strips: frames of the picture's width, as it is turned
  shapoco::gfx2d::StripQueue &queue() { return queue_; }

  // Outside the queue (the calibration screen): the first two strips of the
  // ring as buffers that take turns. Send buffer i (0 or 1) to the rows
  // y .. y + rows - 1; returns at once. Nothing may be drawn into it until
  // drain() has returned. These and the strips of queue() must not be mixed
  // in a frame; drain() waits for both.
  uint16_t *buffer(int i) const { return buf_[i]; }
  void submit(int i, int y, int rows);
  void drain();

 private:
  void sendMadctl();
  void command(uint8_t cmd, const uint8_t *data = nullptr, int n = 0);
  void fillBlack();

  // The port of queue_
  static void lockPort(void *user);
  static void unlockPort(void *user);
  static void sendStrip(void *user, const shapoco::gfx2d::Strip &strip);
  static void waitPort(void *user);
  static void postTransfer(spi_transaction_t *t);
  void queueWindow(int x, int y, int w);

  spi_device_handle_t dev_ = nullptr;
  spi_transaction_t *trans_ = nullptr;  // one per strip of the ring
  spi_transaction_t windowTrans_[5] = {};
  uint8_t windowData_[2][4] = {};
  uint16_t *buf_[2] = {nullptr, nullptr};  // the first two strips of the ring
  shapoco::gfx2d::StripQueue queue_;
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  SemaphoreHandle_t done_[2] = {nullptr, nullptr};  // per core: a transfer ended
  volatile int pending_ = 0;        // strips of submit() on their way
  volatile int windowPending_ = 0;  // of windowTrans_
  int stripH_ = 0;
  bool invert_ = false, bgr_ = true;
  bool flipX_ = false, flipY_ = false;
  bool landscape_ = false, wide_ = false;
};

}  // namespace board

#endif
