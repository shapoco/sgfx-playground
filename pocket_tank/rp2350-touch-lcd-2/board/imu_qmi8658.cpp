#include "imu_qmi8658.hpp"

namespace board {

namespace {
constexpr uint8_t WHO_AM_I = 0x00, CTRL1 = 0x02, CTRL2 = 0x03, CTRL3 = 0x04, CTRL5 = 0x06, CTRL7 = 0x08, AX_L = 0x35;
constexpr uint8_t ID = 0x05;
constexpr unsigned TIMEOUT_US = 3000;
constexpr float G_PER_LSB = 1 / 4096.0f, DPS_PER_LSB = 1 / 32.0f;  // of the ranges set below
}  // namespace

bool Qmi8658::write(uint8_t reg, uint8_t value) {
  const uint8_t b[2] = {reg, value};
  return i2c_write_timeout_us(i2c_, addr_, b, 2, false, TIMEOUT_US) == 2;
}

bool Qmi8658::readBytes(uint8_t reg, uint8_t *data, int n) {
  return i2c_write_timeout_us(i2c_, addr_, &reg, 1, true, TIMEOUT_US) == 1 &&
         i2c_read_timeout_us(i2c_, addr_, data, (size_t)n, false, TIMEOUT_US) == n;
}

bool Qmi8658::init(i2c_inst_t *i2c) {
  i2c_ = i2c;
  static constexpr uint8_t ADDRESSES[] = {0x6B, 0x6A};
  for (uint8_t a : ADDRESSES) {
    addr_ = a;
    uint8_t id = 0;
    if (!readBytes(WHO_AM_I, &id, 1) || id != ID) continue;
    // Registers count up while reading, low byte first; +-8 g and +-1024
    // degrees / s, 448 times a second; low-pass filters at 24 and 60 Hz; on
    if (write(CTRL1, 0x40) && write(CTRL2, 0x24) && write(CTRL3, 0x64) && write(CTRL5, 0x75) && write(CTRL7, 0x03)) return true;
  }
  addr_ = 0;
  return false;
}

bool Qmi8658::read(float accel[3], float gyro[3]) {
  uint8_t d[12];
  if (!addr_ || !readBytes(AX_L, d, 12)) return false;
  auto word = [&](int i) { return (float)(int16_t)(uint16_t)(d[2 * i] | d[2 * i + 1] << 8); };
  static constexpr float SIGN[3] = {-1, 1, -1};  // see the header
  for (int i = 0; i < 3; i++) accel[i] = word(i) * SIGN[i] * G_PER_LSB, gyro[i] = word(3 + i) * SIGN[i] * DPS_PER_LSB;
  return true;
}

}  // namespace board
