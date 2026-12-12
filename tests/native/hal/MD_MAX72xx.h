#pragma once

#include "Arduino.h"

class MD_MAX72XX {
 public:
  enum moduleType_t { FC16_HW };
  enum controlRequest_t { SHUTDOWN, DECODE, SCANLIMIT, INTENSITY, TEST, UPDATE };
  enum controlValue_t { OFF, ON };

  MD_MAX72XX(moduleType_t, int8_t cs, uint8_t devices) {
    assert(cs == 53 && devices == 1);
  }

  bool begin() {
    assert(gpio_modes[53] == OUTPUT && gpio_levels[53] == HIGH);
    ++attempts;
    return true;
  }
  void control(controlRequest_t mode, int value) { controls[mode] = value; }
  void clear() { visible.fill(0); }
  bool setRow(uint8_t row, uint8_t value) {
    assert(controls[UPDATE] == OFF);
    buffer_.at(row) = value;
    return true;
  }
  void update() { visible = buffer_; }

  static inline unsigned attempts = 0;
  static inline std::array<int, 6> controls{};
  static inline std::array<uint8_t, 8> visible{};

 private:
  std::array<uint8_t, 8> buffer_{};
};
