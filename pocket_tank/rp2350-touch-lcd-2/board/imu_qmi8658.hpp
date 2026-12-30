#ifndef BOARD_IMU_QMI8658_HPP
#define BOARD_IMU_QMI8658_HPP

// The motion sensor of the board (QMI8658, on the I2C bus of the touch
// controller, whose driver starts the bus). It is mounted on the back, face
// down behind the landscape screen: seen from the front its X points to the
// left, its Y up and its Z away from the viewer. What is returned is turned to
// the axes of the screen: x right, y up, z out of the glass.

#include "hardware/i2c.h"

namespace board {

class Qmi8658 {
 public:
  // False when no such sensor answers
  bool init(i2c_inst_t *i2c);
  // accel in g, gyro in degrees per second
  bool read(float accel[3], float gyro[3]);
  int address() const { return addr_; }

 private:
  bool write(uint8_t reg, uint8_t value);
  bool readBytes(uint8_t reg, uint8_t *data, int n);
  i2c_inst_t *i2c_ = nullptr;
  uint8_t addr_ = 0;
};

}  // namespace board

#endif
