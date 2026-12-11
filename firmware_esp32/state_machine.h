#pragma once

#include "rtc.h"
#include "storage.h"

namespace token {

enum class InputKind {
  TURN, ENCODER_PRESS, ENCODER_RELEASE, CONFIRM_PRESS, CONFIRM_RELEASE,
  CANCEL_PRESS, CANCEL_RELEASE,
};

struct InputEvent {
  InputKind kind;
  uint32_t at_ms;
  int8_t steps = 0;
};

enum class State {
  BOOT, UNPROVISIONED, LOCKED, PIN_ENTRY, SHOW_TOTP, WAIT_CONFIRMATION,
  HMAC_PROCESSING, BLOCKED, CONFIG, ERROR,
};

enum class Rgb { OFF, RED, GREEN, YELLOW };
enum class PinCheck { MATCH, MISMATCH, ERROR };

struct PinJob {
  char pin[PIN_LENGTH];
  PinSalt salt;
  PinVerifier verifier;
  uint32_t generation;
};

PinCheck check_pin(const PinJob& job);

class StateMachine {
 public:
  explicit StateMachine(Storage& storage) : storage_(storage) {}

  void boot(uint32_t now_ms, bool confirm_held, bool cancel_held);
  void tick(uint32_t now_ms);
  void input(const InputEvent& event, uint32_t now_ms);
  void fault(uint32_t now_ms);
  bool take_pin_job(PinJob& job);
  void finish_pin(uint32_t generation, PinCheck check, uint32_t now_ms);
  bool request_auth(uint32_t now_ms);
  bool finish_auth(uint32_t generation, uint32_t now_ms);
  bool request_config_confirmation(uint32_t now_ms);
  bool config_confirmed() const { return config_confirmed_; }
  bool config_pending() const { return config_pending_; }
  bool finish_config_confirmation(uint32_t generation, uint32_t now_ms);
  void provisioned(uint32_t now_ms);
  bool may_display_totp() const;
  bool totp(const RtcSnapshot& rtc, uint32_t now_ms, TotpCode& code);

  State state() const { return state_; }
  uint32_t generation() const { return generation_; }
  uint8_t selected_digit() const { return digit_; }
  uint8_t pin_count() const { return count_; }
  uint32_t lockout_remaining_s(uint32_t now_ms) const;
  Rgb rgb(uint32_t now_ms, bool rtc_valid) const;

 private:
  void enter(State state, uint32_t now_ms);
  void lock(uint32_t now_ms);
  void add_digit(uint32_t now_ms);

  Storage& storage_;
  State state_ = State::BOOT;
  State config_return_ = State::LOCKED;
  uint32_t generation_ = 0;
  uint32_t activity_ms_ = 0;
  uint32_t entered_ms_ = 0;
  uint32_t requested_ms_ = 0;
  uint32_t held_since_ms_ = 0;
  uint32_t bad_pin_ms_ = 0;
  uint32_t lockout_duration_ms_ = 0;
  char pin_[PIN_LENGTH] = {};
  uint8_t digit_ = 0;
  uint8_t count_ = 0;
  bool pin_pending_ = false;
  bool pin_job_ready_ = false;
  bool bad_pin_ = false;
  bool confirm_down_ = false;
  bool cancel_down_ = false;
  bool config_hold_ = false;
  bool confirm_armed_ = false;
  bool config_pending_ = false;
  bool config_confirmed_ = false;
};

}  // namespace token
