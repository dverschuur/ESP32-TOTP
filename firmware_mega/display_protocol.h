#pragma once

#include "config.h"

namespace mega {

enum class ViewKind : uint8_t {
  WAITING, LINK_LOST, EXPIRED, LOCKED, UNPROVISIONED, PIN, TOTP, CONFIRM,
  PROCESSING, SUCCESS, CONFIG, CONFIRM_CONFIG, BLOCK, ERROR,
};

enum class Pattern : uint8_t { OFF, BAR, WAIT, CHECK, BLOCK };

struct View {
  ViewKind kind;
  // Segundos en TOTP y BLOCK, cantidad ingresada en PIN.
  uint16_t value;
  uint8_t digit;
  // Código de seis cifras o causa truncada al ancho del LCD.
  char text[LCD_COLS + 1];
};

struct DisplayOutput {
  char lines[LCD_ROWS][LCD_COLS + 1];
  Pattern pattern;
  uint8_t columns;
};

class DisplayParser {
 public:
  bool push(uint8_t byte, View& view);

 private:
  char line_[MAX_DISPLAY_LINE + 1] = {};
  uint8_t length_ = 0;
  bool bad_frame_ = false;
  bool saw_cr_ = false;
};

class DisplayLink {
 public:
  void begin(uint32_t now_ms);
  void accept(const View& view, uint32_t now_ms);
  View current(uint32_t now_ms);

 private:
  View latest_ = {};
  uint32_t last_frame_ms_ = 0;
  uint32_t totp_start_ms_ = 0;
  uint32_t totp_duration_ms_ = 0;
};

DisplayOutput render(const View& view);

}  // namespace mega
