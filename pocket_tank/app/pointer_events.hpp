#ifndef APP_POINTER_EVENTS_HPP
#define APP_POINTER_EVENTS_HPP

// Frame::pointer is a state (down or not, where). This turns the states of
// successive frames into the events an interactive application thinks in.
// Optional: include it where it helps.
//
//   static app::PointerEvents events;
//   void app::update(const Frame &frame) {
//     switch (events.next(frame.pointer)) {
//       case app::PointerEvents::DOWN: ui.press(frame.pointer.x, frame.pointer.y); break;
//       case app::PointerEvents::MOVE: ui.drag(frame.pointer.x, frame.pointer.y); break;
//       case app::PointerEvents::UP: ui.release(); break;
//       default: break;
//     }
//   }

#include "app.hpp"

namespace app {

class PointerEvents {
 public:
  enum Event : uint8_t {
    NONE,
    DOWN,   // the pointer went down at (x, y) of the state given
    MOVE,   // it moved while down
    UP,     // it was lifted (x, y of the state are not valid)
    HOVER,  // a mouse moved over the screen with no button down
    LEAVE,  // the mouse left the screen
  };

  // Once per update(), with the frame's pointer: what happened since the
  // previous call (at most one event per frame)
  Event next(const Pointer &p) {
    const Pointer was = prev_;
    prev_ = p;
    if (p.down) {
      if (!was.down) return DOWN;
      return (p.x != was.x || p.y != was.y) ? MOVE : NONE;
    }
    if (was.down) return UP;
    if (p.hover) return (!was.hover || p.x != was.x || p.y != was.y) ? HOVER : NONE;
    return was.hover ? LEAVE : NONE;
  }

 private:
  Pointer prev_ = {};
};

}  // namespace app

#endif
