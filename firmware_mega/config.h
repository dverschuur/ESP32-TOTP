#pragma once

#include <stdint.h>

namespace mega {

constexpr uint8_t MEGA_RX = 19;
constexpr uint32_t DISPLAY_BAUD = 9600;
constexpr uint8_t MAX_DISPLAY_LINE = 64;
constexpr uint32_t DISPLAY_TIMEOUT_MS = 3000;
constexpr uint8_t LCD_ADDRESS = 0;  // Cero detecta la dirección del backpack.
constexpr uint8_t LCD_COLS = 16;
constexpr uint8_t LCD_ROWS = 2;
constexpr uint32_t LCD_RETRY_MS = 1000;
constexpr uint32_t I2C_TIMEOUT_US = 25000;
constexpr uint8_t MATRIX_CS = 53;
constexpr uint8_t MATRIX_INTENSITY = 0;

}  // namespace mega
