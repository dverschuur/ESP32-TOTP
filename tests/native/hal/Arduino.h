#pragma once

#include <cassert>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

constexpr uint8_t INPUT = 0;
constexpr uint8_t LOW = 0;
constexpr uint8_t HIGH = 1;
constexpr uint8_t OUTPUT = 1;
constexpr uint8_t INPUT_PULLUP = 2;
#define F(text) text

inline uint32_t clock_ms = 0;
inline std::array<uint8_t, 70> gpio_levels{};
inline std::array<uint8_t, 70> gpio_modes{};
inline uint32_t millis() { return clock_ms; }
inline void pinMode(uint8_t pin, uint8_t mode) {
  assert(pin < gpio_levels.size() && mode <= INPUT_PULLUP);
  gpio_modes.at(pin) = mode;
}
inline void digitalWrite(uint8_t pin, uint8_t value) { gpio_levels.at(pin) = value; }
inline int digitalRead(uint8_t pin) { return gpio_levels.at(pin); }

struct FakeSerial {
  uint32_t baud = 0;
  std::string input;

  void begin(uint32_t rate) { baud = rate; }
  bool available() const { return !input.empty(); }
  char read() {
    const char value = input.front();
    input.erase(0, 1);
    return value;
  }
  void println(const char*) {}
};

inline FakeSerial Serial;
inline FakeSerial Serial1;
