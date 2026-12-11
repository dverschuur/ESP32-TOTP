#pragma once

#include <stdint.h>

namespace token {

constexpr uint8_t RTC_SDA = 21;
constexpr uint8_t RTC_SCL = 22;
constexpr uint32_t RTC_BUS_HZ = 100000;
constexpr uint16_t RTC_BUS_TIMEOUT_MS = 100;
constexpr uint32_t RTC_POLL_MS = 200;
constexpr uint64_t RTC_MIN_EPOCH_S = 946684800;
constexpr uint64_t RTC_MAX_EPOCH_S = 4102444799;
constexpr uint8_t TOTP_DIGITS = 6;
constexpr uint8_t TOTP_PERIOD_S = 30;
constexpr uint8_t PIN_LENGTH = 4;
constexpr uint32_t PIN_KDF_ITERATIONS = 10000;
constexpr uint8_t FAILS_PER_BLOCK = 3;
constexpr uint8_t KEY_SIZE = 20;
constexpr uint8_t PIN_SALT_SIZE = 16;
constexpr uint8_t PIN_VERIFIER_SIZE = 32;
constexpr uint32_t INPUT_POLL_MS = 5;
constexpr uint32_t SESSION_IDLE_MS = 60000;
constexpr uint32_t CONFIRM_TIMEOUT_MS = 15000;
constexpr uint32_t CONFIG_HOLD_MS = 3000;
constexpr uint32_t PC_BAUD = 115200;
constexpr uint32_t DISPLAY_BAUD = 9600;
constexpr uint32_t DISPLAY_HEARTBEAT_MS = 1000;
constexpr uint8_t DISPLAY_TX = 17;
constexpr uint8_t DISPLAY_UNUSED_RX = 34;
constexpr uint16_t MAX_PC_LINE = 224;
constexpr uint8_t MAX_DISPLAY_LINE = 64;

constexpr uint8_t ENCODER_A = 25;
constexpr uint8_t ENCODER_B = 26;
constexpr uint8_t ENCODER_SW = 32;
constexpr uint8_t CONFIRM_PIN = 13;
constexpr uint8_t CANCEL_PIN = 14;
constexpr uint8_t RGB_RED = 16;
constexpr uint8_t RGB_GREEN = 19;
constexpr uint8_t RGB_BLUE = 23;
constexpr bool RGB_ACTIVE_LOW = false;
constexpr bool ENCODER_REVERSED = false;

}  // namespace token
