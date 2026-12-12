#include <Arduino.h>
#include <new>
#include <string.h>

#include "lcd_driver.h"

namespace mega {
namespace {

constexpr uint32_t LCD_REFRESH_MS = 1000;

uint8_t locate_lcd() {
  // Rangos de PCF8574, PCF8574A y MCP23008 probados por hd44780_I2Cexp.
  constexpr uint8_t STARTS[] = {0x20, 0x38};
  for (uint8_t start : STARTS) {
    for (uint8_t address = start; address < start + 8; ++address) {
      Wire.beginTransmission(address);
      const uint8_t status = Wire.endTransmission();
      if (Wire.getWireTimeoutFlag()) return 0;
      if (status == 0) return address;
      if (status != 2) return 0;  // Solo continuar ante NACK de dirección.
    }
  }
  return 0;
}

bool write_row(hd44780_I2Cexp& lcd, uint8_t row, const char* text) {
  if (lcd.setCursor(0, row) != 0 || Wire.getWireTimeoutFlag()) return false;
  for (uint8_t col = 0; col < LCD_COLS; ++col) {
    if (lcd.write(static_cast<uint8_t>(text[col])) != 1 || Wire.getWireTimeoutFlag()) return false;
  }
  return true;
}

}  // namespace

void LcdDriver::begin() {
  Wire.begin();
  Wire.setClock(100000);
  Wire.setWireTimeout(I2C_TIMEOUT_US, true);
  last_attempt_ms_ = millis() - LCD_RETRY_MS;
}

bool LcdDriver::try_initialize() {
  if (ready_ || static_cast<uint32_t>(millis() - last_attempt_ms_) < LCD_RETRY_MS) return false;
  Wire.clearWireTimeoutFlag();
  const uint8_t address = address_ == 0 ? locate_lcd() : address_;
  if (address != 0) {
    if (lcd_) lcd_->~hd44780_I2Cexp();
    memset(storage_, 0, sizeof(storage_));
    lcd_ = new (storage_) hd44780_I2Cexp(address);
    ready_ = lcd_->begin(LCD_COLS, LCD_ROWS) == 0 && !Wire.getWireTimeoutFlag();
  }
  last_attempt_ms_ = millis();
  displayed_ = false;
  return ready_;
}

void LcdDriver::show(const DisplayOutput& output) {
  if (!ready_) return;
  const uint32_t now_ms = millis();
  const bool refresh = !displayed_ || now_ms - last_refresh_ms_ >= LCD_REFRESH_MS;
  Wire.clearWireTimeoutFlag();
  for (uint8_t line = 0; line < LCD_ROWS; ++line) {
    const char* text = output.lines[line];
    if (!refresh && memcmp(text, previous_[line], LCD_COLS) == 0) continue;
    if (!write_row(*lcd_, line, text)) {
      ready_ = false;
      last_attempt_ms_ = millis();
      return;
    }
    memcpy(previous_[line], text, sizeof(previous_[line]));
  }
  if (refresh) last_refresh_ms_ = now_ms;
  displayed_ = true;
}

}  // namespace mega
