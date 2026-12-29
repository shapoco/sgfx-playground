#ifndef BOARD_DEVICE_HPP
#define BOARD_DEVICE_HPP

// The devices of the Cheap Yellow Display (ESP32-2432S028R): panel and
// touch, ready to use. The first start asks for a calibration
// (touch_calib.hpp) and keeps it in NVS; so does a start with a finger on the
// screen. The calibration is done upright and holds for the landscape
// picture as well. Board glue: an application does not need to change this
// file. After ShapoGFX 1.26.0's example/cyd/components/cyd_board/cyd_board.hpp.

#include "panel_spi.hpp"
#include "touch_xpt2046.hpp"

namespace board {

class Device {
 public:
  // False when the ring of `strips` strips of `stripH` rows does not fit
  // (Panel::init()). `landscape`: the screen is 320 x 240 after it
  // (Panel::setLandscape()), else 240 x 320. Returns after the calibration,
  // if one was due.
  bool init(int stripH, bool landscape, int strips);
  Panel &panel() { return panel_; }
  Touch &touch() { return touch_; }
  // True while the screen is touched, with the place in pixels of the
  // picture, whichever way it is turned
  bool readTouch(int &x, int &y);

 private:
  bool touchedAtStart();
  void calibrate(int stripH);
  void runCalibration(int stripH, touchcalib::Data &d);
  Panel panel_;
  Touch touch_;
};

}  // namespace board

#endif
