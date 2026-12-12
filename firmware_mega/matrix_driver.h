#pragma once

#include <MD_MAX72xx.h>

#include "display_protocol.h"

namespace mega {

enum class Rotation : uint8_t { DEG_0, DEG_90, DEG_180, DEG_270 };

constexpr uint8_t MATRIX_SIDE = 8;
using MatrixRows = uint8_t[MATRIX_SIDE];
void matrix_rows(Pattern pattern, uint8_t columns, Rotation rotation, MatrixRows& rows);

class MatrixDriver {
 public:
  MatrixDriver(MD_MAX72XX::moduleType_t type, Rotation rotation)
      : matrix_(type, MATRIX_CS, 1), rotation_(rotation) {}

  void begin();
  void show(const DisplayOutput& output);

 private:
  MD_MAX72XX matrix_;
  Rotation rotation_;
  Pattern previous_pattern_ = Pattern::OFF;
  uint8_t previous_columns_ = 0;
  bool ready_ = false;
};

}  // namespace mega
