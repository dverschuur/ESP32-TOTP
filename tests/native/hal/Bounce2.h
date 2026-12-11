#pragma once

#include "Arduino.h"

namespace Bounce2 {

class Button {
 public:
  void attach(uint8_t pin, uint8_t mode) {
    assert(mode == INPUT_PULLUP);
    pin_ = pin;
    current_ = sampled_ = digitalRead(pin);
  }

  void interval(uint16_t duration_ms) { duration_ms_ = duration_ms; }
  void setPressedState(uint8_t state) { pressed_state_ = state; }
  bool isPressed() const { return current_ == pressed_state_; }
  bool pressed() const { return changed_ && isPressed(); }
  bool released() const { return changed_ && !isPressed(); }

  void update() {
    changed_ = false;
    const int raw = digitalRead(pin_);
    if (raw != sampled_) {
      last_change_ms_ = millis();
      sampled_ = raw;
    } else if (raw != current_ && millis() - last_change_ms_ >= duration_ms_) {
      current_ = raw;
      changed_ = true;
    }
  }

 private:
  uint8_t pin_ = 0;
  uint8_t pressed_state_ = LOW;
  uint16_t duration_ms_ = 0;
  uint32_t last_change_ms_ = 0;
  int sampled_ = HIGH;
  int current_ = HIGH;
  bool changed_ = false;
};

}  // namespace Bounce2
