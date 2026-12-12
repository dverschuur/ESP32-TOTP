#pragma once

#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

#include "display_protocol.h"

namespace mega {

class LcdDriver {
 public:
  explicit LcdDriver(uint8_t address) : address_(address) {}
  LcdDriver(const LcdDriver&) = delete;
  LcdDriver& operator=(const LcdDriver&) = delete;

  void begin();
  bool ready() const { return ready_; }
  bool try_initialize();
  void show(const DisplayOutput& output);

 private:
  const uint8_t address_;
  // Se reconstruye el controlador con dirección explícita para cada intento.
  alignas(hd44780_I2Cexp) unsigned char storage_[sizeof(hd44780_I2Cexp)] = {};
  hd44780_I2Cexp* lcd_ = nullptr;
  char previous_[LCD_ROWS][LCD_COLS + 1] = {};
  uint32_t last_attempt_ms_ = 0;
  uint32_t last_refresh_ms_ = 0;
  bool ready_ = false;
  bool displayed_ = false;
};

}  // namespace mega
