#include "state_machine.h"

#include <string.h>

namespace token {
namespace {

constexpr uint32_t BLINK_MS = 250;
constexpr uint32_t PIN_ALERT_MS = 1000;

bool after(uint32_t event_ms, uint32_t start_ms) {
  const uint32_t elapsed_ms = event_ms - start_ms;
  return elapsed_ms != 0 && elapsed_ms < 0x80000000UL;
}

}  // namespace

PinCheck check_pin(const PinJob& job) {
  PinVerifier derived;
  const bool ok = derive_pin(job.pin, job.salt, derived);
  const bool matches = ok && constant_equal(derived, job.verifier, sizeof(derived));
  wipe(derived, sizeof(derived));
  return !ok ? PinCheck::ERROR : matches ? PinCheck::MATCH : PinCheck::MISMATCH;
}

void StateMachine::boot(uint32_t now_ms, bool confirm_held, bool cancel_held) {
  if (state_ != State::BOOT) return;
  confirm_down_ = confirm_held;
  cancel_down_ = cancel_held;
  switch (storage_.load()) {
    case StorageStatus::UNPROVISIONED:
      enter(State::UNPROVISIONED, now_ms);
      config_hold_ = confirm_held && cancel_held;
      held_since_ms_ = now_ms;
      return;
    case StorageStatus::READY:
      lock(now_ms);
      return;
    default:
      enter(State::ERROR, now_ms);
  }
}

void StateMachine::enter(State next, uint32_t now_ms) {
  ++generation_;
  state_ = next;
  entered_ms_ = now_ms;
  config_hold_ = false;
  confirm_armed_ = false;
  config_pending_ = false;
  config_confirmed_ = false;
  wipe(pin_, sizeof(pin_));
  count_ = 0;
  digit_ = 0;
}

void StateMachine::lock(uint32_t now_ms) {
  if (pin_pending_) {
    pin_pending_ = false;
    pin_job_ready_ = false;
    if (storage_.finish_pin_attempt(false) != PinResult::REJECTED) {
      enter(State::ERROR, now_ms);
      return;
    }
  }
  const Record* record = storage_.record();
  if (!record) {
    enter(storage_.status() == StorageStatus::UNPROVISIONED ? State::UNPROVISIONED
                                                           : State::ERROR, now_ms);
    return;
  }
  lockout_duration_ms_ = record->lockout_seconds * 1000UL;
  enter(lockout_duration_ms_ ? State::BLOCKED : State::LOCKED, now_ms);
}

void StateMachine::fault(uint32_t now_ms) {
  if (pin_pending_) {
    storage_.finish_pin_attempt(false);
    pin_pending_ = false;
    pin_job_ready_ = false;
  }
  enter(State::ERROR, now_ms);
}

void StateMachine::tick(uint32_t now_ms) {
  if (bad_pin_ && now_ms - bad_pin_ms_ >= PIN_ALERT_MS) bad_pin_ = false;
  if (state_ == State::BLOCKED && now_ms - entered_ms_ >= lockout_duration_ms_) {
    enter(storage_.expire_penalty() ? State::LOCKED : State::ERROR, now_ms);
    return;
  }
  if (state_ == State::CONFIG && now_ms - entered_ms_ >= SESSION_IDLE_MS) {
    enter(config_return_, now_ms);
    return;
  }
  if (config_pending_ && now_ms - requested_ms_ >= CONFIRM_TIMEOUT_MS) {
    ++generation_;
    config_pending_ = false;
    config_confirmed_ = false;
    confirm_armed_ = false;
  }
  if ((state_ == State::PIN_ENTRY || state_ == State::SHOW_TOTP
       || state_ == State::WAIT_CONFIRMATION || state_ == State::HMAC_PROCESSING)
      && now_ms - activity_ms_ >= SESSION_IDLE_MS) {
    lock(now_ms);
    return;
  }
  if ((state_ == State::WAIT_CONFIRMATION || state_ == State::HMAC_PROCESSING)
      && now_ms - requested_ms_ >= CONFIRM_TIMEOUT_MS) {
    enter(State::SHOW_TOTP, now_ms);
    return;
  }
  if (config_hold_ && now_ms - held_since_ms_ >= CONFIG_HOLD_MS) {
    config_return_ = state_ == State::UNPROVISIONED ? State::UNPROVISIONED : State::LOCKED;
    enter(State::CONFIG, now_ms);
  }
}

void StateMachine::input(const InputEvent& event, uint32_t now_ms) {
  // Procesar el flanco antes de vencer el gesto evita aceptar una liberación ya observada.
  if (event.kind == InputKind::CONFIRM_RELEASE || event.kind == InputKind::CANCEL_RELEASE) {
    if (config_hold_) {
      config_hold_ = false;
      if (state_ == State::SHOW_TOTP) lock(now_ms);
    }
  }
  tick(now_ms);
  switch (event.kind) {
    case InputKind::TURN:
      if (state_ == State::PIN_ENTRY && !pin_pending_ && event.steps != 0) {
        digit_ = static_cast<uint8_t>((digit_ + event.steps % 10 + 10) % 10);
        activity_ms_ = now_ms;
      }
      return;
    case InputKind::ENCODER_PRESS:
      if (cancel_down_) return;
      if (state_ == State::LOCKED) {
        bad_pin_ = false;
        enter(State::PIN_ENTRY, now_ms);
        activity_ms_ = now_ms;
      } else if (state_ == State::PIN_ENTRY && !pin_pending_) {
        add_digit(now_ms);
      }
      return;
    case InputKind::CONFIRM_PRESS:
      if (confirm_down_) return;
      confirm_down_ = true;
      if (confirm_armed_ && after(event.at_ms, requested_ms_)) {
        if (state_ == State::WAIT_CONFIRMATION) {
          enter(State::HMAC_PROCESSING, now_ms);
          activity_ms_ = now_ms;
        } else if (config_pending_) {
          config_confirmed_ = true;
          confirm_armed_ = false;
        }
      }
      return;
    case InputKind::CONFIRM_RELEASE:
      confirm_down_ = false;
      if ((state_ == State::WAIT_CONFIRMATION || (config_pending_ && !config_confirmed_))
          && after(event.at_ms, requested_ms_)) {
        confirm_armed_ = true;
      }
      return;
    case InputKind::CANCEL_PRESS:
      if (cancel_down_) return;
      cancel_down_ = true;
      if (state_ == State::SHOW_TOTP && confirm_down_) {
        ++generation_;
        config_hold_ = true;
        held_since_ms_ = now_ms;
        activity_ms_ = now_ms;
      } else if (state_ == State::CONFIG) {
        enter(config_return_, now_ms);
      } else if (state_ == State::PIN_ENTRY || state_ == State::SHOW_TOTP
                 || state_ == State::WAIT_CONFIRMATION || state_ == State::HMAC_PROCESSING) {
        lock(now_ms);
      }
      return;
    case InputKind::CANCEL_RELEASE:
      cancel_down_ = false;
      return;
    case InputKind::ENCODER_RELEASE:
      return;
  }
}

void StateMachine::add_digit(uint32_t now_ms) {
  pin_[count_++] = static_cast<char>('0' + digit_);
  activity_ms_ = now_ms;
  if (count_ != PIN_LENGTH) return;
  if (!storage_.reserve_pin_attempt()) {
    fault(now_ms);
    return;
  }
  pin_pending_ = true;
  pin_job_ready_ = true;
  // La vista expone como máximo tres posiciones confirmadas.
  count_ = 0;
  digit_ = 0;
}

bool StateMachine::take_pin_job(PinJob& job) {
  if (!pin_job_ready_) return false;
  const Record& record = *storage_.record();
  memcpy(job.pin, pin_, sizeof(job.pin));
  memcpy(job.salt, record.pin_salt, sizeof(job.salt));
  memcpy(job.verifier, record.pin_verifier, sizeof(job.verifier));
  job.generation = generation_;
  wipe(pin_, sizeof(pin_));
  pin_job_ready_ = false;
  return true;
}

void StateMachine::finish_pin(uint32_t generation, PinCheck check, uint32_t now_ms) {
  tick(now_ms);
  if (!pin_pending_ || pin_job_ready_ || generation != generation_) return;
  if (check == PinCheck::ERROR) {
    fault(now_ms);
    return;
  }
  pin_pending_ = false;
  const PinResult result = storage_.finish_pin_attempt(check == PinCheck::MATCH);
  if (result == PinResult::VERIFIED) {
    enter(State::SHOW_TOTP, now_ms);
  } else if (result == PinResult::REJECTED) {
    bad_pin_ = true;
    bad_pin_ms_ = now_ms;
    lock(now_ms);
  } else {
    enter(State::ERROR, now_ms);
  }
}

bool StateMachine::request_auth(uint32_t now_ms) {
  tick(now_ms);
  if (state_ != State::SHOW_TOTP || config_hold_ || cancel_down_) return false;
  enter(State::WAIT_CONFIRMATION, now_ms);
  requested_ms_ = now_ms;
  confirm_armed_ = !confirm_down_;
  return true;
}

bool StateMachine::finish_auth(uint32_t generation, uint32_t now_ms) {
  tick(now_ms);
  if (state_ != State::HMAC_PROCESSING || generation != generation_) return false;
  enter(State::SHOW_TOTP, now_ms);
  return true;
}

bool StateMachine::request_config_confirmation(uint32_t now_ms) {
  tick(now_ms);
  if (state_ != State::CONFIG || config_pending_) return false;
  ++generation_;
  requested_ms_ = now_ms;
  config_pending_ = true;
  confirm_armed_ = !confirm_down_;
  return true;
}

bool StateMachine::finish_config_confirmation(uint32_t generation, uint32_t now_ms) {
  tick(now_ms);
  if (!config_confirmed_ || generation != generation_) return false;
  ++generation_;
  config_pending_ = false;
  config_confirmed_ = false;
  confirm_armed_ = false;
  return true;
}

void StateMachine::provisioned(uint32_t now_ms) {
  if (state_ == State::CONFIG && storage_.record()) lock(now_ms);
}

bool StateMachine::may_display_totp() const {
  return state_ == State::SHOW_TOTP && !config_hold_ && !cancel_down_;
}

bool StateMachine::totp(const RtcSnapshot& rtc, uint32_t now_ms, TotpCode& code) {
  tick(now_ms);
  code = {};
  return may_display_totp() && generate_totp(storage_.record()->totp_key, rtc, code);
}

uint32_t StateMachine::lockout_remaining_s(uint32_t now_ms) const {
  const uint32_t elapsed_ms = now_ms - entered_ms_;
  if (state_ != State::BLOCKED || elapsed_ms >= lockout_duration_ms_) return 0;
  return (lockout_duration_ms_ - elapsed_ms + 999) / 1000;
}

Rgb StateMachine::rgb(uint32_t now_ms, bool rtc_valid) const {
  if (state_ == State::ERROR || (state_ == State::SHOW_TOTP && !rtc_valid && !config_hold_)) {
    return ((now_ms - entered_ms_) / BLINK_MS) % 2 == 0 ? Rgb::RED : Rgb::OFF;
  }
  if (bad_pin_) {
    return ((now_ms - bad_pin_ms_) / BLINK_MS) % 2 == 0 ? Rgb::RED : Rgb::OFF;
  }
  if (state_ == State::SHOW_TOTP && !config_hold_) return Rgb::GREEN;
  if (state_ == State::PIN_ENTRY || state_ == State::WAIT_CONFIRMATION
      || state_ == State::HMAC_PROCESSING || state_ == State::CONFIG || config_hold_) {
    return Rgb::YELLOW;
  }
  return Rgb::RED;
}

}  // namespace token
