#include <Arduino.h>

#include "input.h"

namespace token {
namespace {

constexpr uint16_t DEBOUNCE_MS = 20;

void attach(Bounce2::Button& button, uint8_t pin) {
  button.attach(pin, INPUT_PULLUP);
  button.interval(DEBOUNCE_MS);
  button.setPressedState(LOW);
}

void read_button(Bounce2::Button& button, InputKind press, InputKind release,
                 uint32_t event_ms, InputEvent* events, uint8_t& count) {
  button.update();
  if (button.pressed()) {
    events[count++] = {press, event_ms};
  } else if (button.released()) {
    events[count++] = {release, event_ms};
  }
}

void rgb_channel(uint8_t pin, bool lit) {
  digitalWrite(pin, (lit != RGB_ACTIVE_LOW) ? HIGH : LOW);
}

}  // namespace

void Input::begin(uint32_t now_ms) {
  pinMode(ENCODER_A, INPUT_PULLUP);
  pinMode(ENCODER_B, INPUT_PULLUP);
  encoder_.tick(digitalRead(ENCODER_A), digitalRead(ENCODER_B));
  position_ = encoder_.getPosition();
  attach(encoder_sw_, ENCODER_SW);
  attach(confirm_, CONFIRM_PIN);
  attach(cancel_, CANCEL_PIN);
  last_buttons_ms_ = now_ms;
  confirm_edge_ms_ = now_ms;
  confirm_raw_held_ = digitalRead(CONFIRM_PIN) == LOW;
}

uint8_t Input::poll(uint32_t now_ms, InputEvent (&events)[4]) {
  uint8_t count = 0;
  encoder_.tick(digitalRead(ENCODER_A), digitalRead(ENCODER_B));
  const long position = encoder_.getPosition();
  if (position != position_) {
    const int8_t direction = position > position_ ? 1 : -1;
    position_ = position;
    events[count++] = {InputKind::TURN, now_ms,
                       ENCODER_REVERSED ? static_cast<int8_t>(-direction) : direction};
  }
  if (now_ms - last_buttons_ms_ >= INPUT_POLL_MS) {
    last_buttons_ms_ = now_ms;
    const bool confirm_raw = digitalRead(CONFIRM_PIN) == LOW;
    if (confirm_raw != confirm_raw_held_) {
      confirm_raw_held_ = confirm_raw;
      confirm_edge_ms_ = now_ms;
    }
    read_button(confirm_, InputKind::CONFIRM_PRESS, InputKind::CONFIRM_RELEASE,
                confirm_edge_ms_, events, count);
    read_button(cancel_, InputKind::CANCEL_PRESS, InputKind::CANCEL_RELEASE,
                now_ms, events, count);
    read_button(encoder_sw_, InputKind::ENCODER_PRESS, InputKind::ENCODER_RELEASE,
                now_ms, events, count);
  }
  return count;
}

void begin_rgb() {
  pinMode(RGB_RED, OUTPUT);
  pinMode(RGB_GREEN, OUTPUT);
  pinMode(RGB_BLUE, OUTPUT);
  show_rgb(Rgb::OFF);
}

void show_rgb(Rgb color) {
  rgb_channel(RGB_RED, color == Rgb::RED || color == Rgb::YELLOW);
  rgb_channel(RGB_GREEN, color == Rgb::GREEN || color == Rgb::YELLOW);
  rgb_channel(RGB_BLUE, false);
}

}  // namespace token
