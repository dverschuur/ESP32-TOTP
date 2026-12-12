#include <Arduino.h>
#include <SPI.h>
#include <string.h>

#include "matrix_driver.h"

namespace mega {

void matrix_rows(Pattern pattern, uint8_t columns, Rotation rotation, MatrixRows& rows) {
  memset(rows, 0, sizeof(rows));
  constexpr MatrixRows WAIT = {0x7e, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x7e};
  constexpr MatrixRows CHECK = {0, 0, 0x80, 0x40, 0x22, 0x14, 0x08, 0};
  for (uint8_t y = 0; y < MATRIX_SIDE; ++y) {
    for (uint8_t x = 0; x < MATRIX_SIDE; ++x) {
      const uint8_t bit = 1U << x;
      const bool lit = (pattern == Pattern::BAR && x < columns)
          || (pattern == Pattern::WAIT && (WAIT[y] & bit))
          || (pattern == Pattern::CHECK && (CHECK[y] & bit))
          || (pattern == Pattern::BLOCK && (x == y || x + y == MATRIX_SIDE - 1));
      if (!lit) continue;
      constexpr uint8_t LAST = MATRIX_SIDE - 1;
      switch (rotation) {
        case Rotation::DEG_0: rows[y] |= bit; break;
        case Rotation::DEG_90: rows[x] |= 1U << (LAST - y); break;
        case Rotation::DEG_180: rows[LAST - y] |= 1U << (LAST - x); break;
        case Rotation::DEG_270: rows[LAST - x] |= 1U << y; break;
      }
    }
  }
}

void MatrixDriver::begin() {
  // El constructor sin pines de datos y reloj selecciona SPI físico D51/D52.
  digitalWrite(MATRIX_CS, HIGH);
  pinMode(MATRIX_CS, OUTPUT);
  if (!matrix_.begin()) return;
  matrix_.control(MD_MAX72XX::SHUTDOWN, MD_MAX72XX::ON);
  matrix_.control(MD_MAX72XX::DECODE, MD_MAX72XX::OFF);
  matrix_.control(MD_MAX72XX::SCANLIMIT, MATRIX_SIDE - 1);
  matrix_.control(MD_MAX72XX::INTENSITY, MATRIX_INTENSITY);
  matrix_.control(MD_MAX72XX::TEST, MD_MAX72XX::OFF);
  matrix_.clear();
  matrix_.control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
  matrix_.control(MD_MAX72XX::SHUTDOWN, MD_MAX72XX::OFF);
  ready_ = true;
}

void MatrixDriver::show(const DisplayOutput& output) {
  if (!ready_ || (output.pattern == previous_pattern_ && output.columns == previous_columns_)) return;
  MatrixRows rows;
  matrix_rows(output.pattern, output.columns, rotation_, rows);
  for (uint8_t row = 0; row < MATRIX_SIDE; ++row) {
    matrix_.setRow(row, rows[row]);
  }
  matrix_.update();
  previous_pattern_ = output.pattern;
  previous_columns_ = output.columns;
}

}  // namespace mega
