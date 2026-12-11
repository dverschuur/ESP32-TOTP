#pragma once

#include "Arduino.h"
#include "Wire.h"

inline TwoWire Wire;

class hd44780_I2Cexp {
 public:
  explicit hd44780_I2Cexp(uint8_t address) { assert(address == 0); }

  int begin(uint8_t columns, uint8_t rows) {
    assert(columns == 16 && rows == 2);
    ++attempts;
    return !connected;
  }
  int setCursor(uint8_t column, uint8_t row) {
    assert(column == 0 && row < 2);
    row_ = row;
    lines[row].clear();
    return !connected;
  }
  size_t write(uint8_t character) {
    if (fail_write) {
      clock_ms += 25;
      Wire.timed_out = true;
      return 0;
    }
    lines[row_] += static_cast<char>(character);
    return 1;
  }

  bool connected = true;
  bool fail_write = false;
  unsigned attempts = 0;
  std::string lines[2];

 private:
  uint8_t row_ = 0;
};
