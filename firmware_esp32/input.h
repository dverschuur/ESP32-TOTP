#pragma once

#include <Bounce2.h>
#include <RotaryEncoder.h>

#include "state_machine.h"

namespace token {

constexpr RotaryEncoder::LatchMode ENCODER_LATCH = RotaryEncoder::LatchMode::FOUR3;

class Input {
 public:
  void begin(uint32_t now_ms);
  bool confirm_held() const { return confirm_.isPressed(); }
  bool cancel_held() const { return cancel_.isPressed(); }
  // Un giro y como máximo un flanco por pulsador en cada sondeo.
  uint8_t poll(uint32_t now_ms, InputEvent (&events)[4]);

 private:
  RotaryEncoder encoder_{ENCODER_LATCH};
  Bounce2::Button encoder_sw_;
  Bounce2::Button confirm_;
  Bounce2::Button cancel_;
  long position_ = 0;
  uint32_t last_buttons_ms_ = 0;
  uint32_t confirm_edge_ms_ = 0;
  bool confirm_raw_held_ = false;
};

void begin_rgb();
void show_rgb(Rgb color);

}  // namespace token
