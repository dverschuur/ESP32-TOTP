#include "controller.h"

#include <string.h>

namespace token {
namespace {

constexpr uint32_t RTC_FRESH_MS = 3 * RTC_POLL_MS;
constexpr uint32_t SUCCESS_MS = 1000;

const char* state_name(State state) {
  switch (state) {
    case State::BOOT: return "BOOT";
    case State::UNPROVISIONED: return "UNPROVISIONED";
    case State::LOCKED: return "LOCKED";
    case State::PIN_ENTRY: return "PIN_ENTRY";
    case State::SHOW_TOTP: return "SHOW_TOTP";
    case State::WAIT_CONFIRMATION: return "WAIT_CONFIRMATION";
    case State::HMAC_PROCESSING: return "HMAC_PROCESSING";
    case State::BLOCKED: return "BLOCKED";
    case State::CONFIG: return "CONFIG";
    default: return "ERROR";
  }
}

}  // namespace

Frame pc_frame_for_send(const PcReply& reply, uint32_t generation, uint32_t now_ms) {
  if (reply.guarded_mac) {
    if (now_ms - reply.started_ms >= CONFIRM_TIMEOUT_MS) return error_frame(reply.id, Reason::TIMEOUT);
    if (generation != reply.generation) return error_frame(reply.id, Reason::CANCELLED);
  }
  return reply.frame;
}

CryptoReply execute_crypto(const CryptoWork& work) {
  CryptoReply result = {};
  result.kind = work.kind;
  result.generation = work.generation;
  switch (work.kind) {
    case CryptoKind::PIN:
      result.pin = check_pin(work.pin);
      break;
    case CryptoKind::AUTH:
      memcpy(result.id, work.id, sizeof(result.id));
      result.ok = auth_mac(work.key, work.id, work.nonce, result.mac);
      break;
    case CryptoKind::TOTP:
      result.step = work.rtc.epoch_s / TOTP_PERIOD_S;
      result.ok = generate_totp(work.key, work.rtc, result.totp);
      break;
  }
  return result;
}

void Controller::boot(uint32_t now_ms, bool confirm_held, bool cancel_held) {
  state_.boot(now_ms, confirm_held, cancel_held);
}

bool Controller::send(const Frame& frame, uint32_t now_ms) {
  PcReply reply = {};
  reply.frame = frame;
  if (port_.send_pc(reply)) return true;
  state_.fault(now_ms);
  clear_pending();
  return false;
}

void Controller::clear_pending() {
  wipe(&pending_, sizeof(pending_));
  dispatched_ = false;
}

void Controller::reject(Reason reason, uint32_t now_ms) {
  const Frame error = error_frame(pending_.id, reason);
  clear_pending();
  send(error, now_ms);
}

void Controller::fault(uint32_t now_ms) {
  if (state_.state() != State::ERROR) state_.fault(now_ms);
  if (pending_.kind != CommandKind::INVALID) reject(Reason::INTERNAL, now_ms);
}

void Controller::reconcile(uint32_t now_ms) {
  state_.tick(now_ms);
  if (pending_.kind == CommandKind::INVALID) return;
  if (now_ms - requested_ms_ >= CONFIRM_TIMEOUT_MS) {
    reject(Reason::TIMEOUT, now_ms);
  } else if (pending_.kind == CommandKind::AUTH) {
    const State state = state_.state();
    if (state != State::WAIT_CONFIRMATION && state != State::HMAC_PROCESSING) {
      reject(state == State::ERROR ? Reason::INTERNAL : Reason::CANCELLED, now_ms);
    }
  } else if (!state_.config_pending()) {
    reject(state_.state() == State::ERROR ? Reason::INTERNAL : Reason::CANCELLED, now_ms);
  }
}

void Controller::command(const Command& command, uint32_t now_ms) {
  reconcile(now_ms);
  if (command.error != Reason::NONE) {
    send(error_frame(command.id, command.error), now_ms);
    return;
  }
  if (command.kind == CommandKind::HELLO) {
    send(hello_frame(command.id), now_ms);
    return;
  }
  if (command.kind == CommandKind::STATUS) {
    send(status_frame(command.id, state_name(state_.state()), rtc_valid(now_ms)), now_ms);
    return;
  }

  Reason denied = Reason::NONE;
  if (pending_.kind != CommandKind::INVALID) {
    denied = Reason::BUSY;
  } else if (command.kind == CommandKind::AUTH) {
    if (state_.state() == State::BLOCKED) denied = Reason::BLOCKED;
    else if (!state_.request_auth(now_ms)) denied = Reason::LOCKED;
  } else if (command.kind == CommandKind::PROVISION && storage_.record()) {
    denied = Reason::ALREADY_PROVISIONED;
  } else if (command.kind == CommandKind::TIME && !storage_.record()) {
    denied = Reason::NOT_CONFIG;
  } else if (command.kind != CommandKind::PROVISION && command.kind != CommandKind::TIME) {
    denied = Reason::BAD_FRAME;
  } else if (!state_.request_config_confirmation(now_ms)) {
    denied = Reason::NOT_CONFIG;
  }
  if (denied != Reason::NONE) {
    send(error_frame(command.id, denied), now_ms);
    return;
  }

  pending_ = command;
  requested_ms_ = now_ms;
  request_generation_ = state_.generation();
  send(pending_frame(command.id), now_ms);
}

void Controller::input(const InputEvent& event, uint32_t now_ms) {
  state_.input(event, now_ms);
  reconcile(now_ms);
}

void Controller::dispatch(uint32_t now_ms) {
  if (pending_.kind == CommandKind::INVALID || dispatched_) return;
  if (pending_.kind == CommandKind::AUTH) {
    if (state_.state() != State::HMAC_PROCESSING) return;
    CryptoWork work = {};
    work.kind = CryptoKind::AUTH;
    request_generation_ = work.generation = state_.generation();
    memcpy(work.id, pending_.id, sizeof(work.id));
    memcpy(work.nonce, pending_.nonce, sizeof(work.nonce));
    memcpy(work.key, storage_.record()->hmac_key, sizeof(work.key));
    dispatched_ = port_.start_crypto(work);
    wipe(&work, sizeof(work));
    if (!dispatched_) fault(now_ms);
    return;
  }
  if (!state_.config_confirmed()) return;
  if (pending_.kind == CommandKind::TIME) {
    rtc_ = {};
    dispatched_ = port_.start_time({pending_.epoch_s, request_generation_, requested_ms_,
                                   pending_.received_ms});
    if (!dispatched_) fault(now_ms);
    return;
  }
  if (state_.finish_config_confirmation(request_generation_, now_ms)
      && storage_.provision_initial(pending_.record)) {
    const Frame reply = ok_frame(pending_.id, pending_.kind);
    clear_pending();
    state_.provisioned(now_ms);
    send(reply, now_ms);
  } else {
    state_.fault(now_ms);
    reject(Reason::STORAGE, now_ms);
  }
}

void Controller::poll(uint32_t now_ms) {
  reconcile(now_ms);
  dispatch(now_ms);
  CryptoWork work = {};
  if (state_.take_pin_job(work.pin)) {
    work.kind = CryptoKind::PIN;
    work.generation = work.pin.generation;
    const bool started = port_.start_crypto(work);
    wipe(&work, sizeof(work));
    if (!started) fault(now_ms);
  }
  if (state_.may_display_totp() && rtc_valid(now_ms)) schedule_totp();
  else if (totp_cached_) {
    wipe(&cached_, sizeof(cached_));
    totp_cached_ = false;
  }
}

void Controller::schedule_totp() {
  const uint64_t step = rtc_.epoch_s / TOTP_PERIOD_S;
  const uint32_t generation = state_.generation();
  if ((totp_cached_ && cached_.step == step && cached_generation_ == generation)
      || (totp_queued_ && queued_step_ == step && queued_generation_ == generation)) return;
  CryptoWork work = {};
  work.kind = CryptoKind::TOTP;
  work.generation = generation;
  work.rtc = rtc_;
  memcpy(work.key, storage_.record()->totp_key, sizeof(work.key));
  // El cálculo de presentación se puede reintentar sin perder eventos sensibles.
  if (port_.start_crypto(work)) {
    queued_step_ = step;
    queued_generation_ = generation;
    totp_queued_ = true;
  }
  wipe(&work, sizeof(work));
}

void Controller::update_rtc(RtcSnapshot snapshot) { rtc_ = snapshot; }

void Controller::crypto_result(const CryptoReply& reply, uint32_t now_ms) {
  reconcile(now_ms);
  if (reply.kind == CryptoKind::PIN) {
    state_.finish_pin(reply.generation, reply.pin, now_ms);
    return;
  }
  if (reply.kind == CryptoKind::TOTP) {
    if (reply.generation == queued_generation_ && reply.step == queued_step_) {
      totp_queued_ = false;
      if (reply.generation == state_.generation() && state_.may_display_totp()
          && rtc_valid(now_ms) && reply.step == rtc_.epoch_s / TOTP_PERIOD_S) {
        if (reply.ok) {
          cached_ = reply.totp;
          cached_generation_ = reply.generation;
          totp_cached_ = true;
        } else {
          fault(now_ms);
        }
      }
    }
    return;
  }
  if (pending_.kind != CommandKind::AUTH || !dispatched_
      || reply.generation != request_generation_ || memcmp(reply.id, pending_.id, sizeof(reply.id)) != 0
      || !state_.finish_auth(reply.generation, now_ms)) return;
  if (!reply.ok) {
    reject(Reason::CRYPTO, now_ms);
    return;
  }
  PcReply response = {};
  response.frame = mac_frame(pending_.id, reply.mac);
  memcpy(response.id, pending_.id, sizeof(response.id));
  response.guarded_mac = true;
  response.started_ms = requested_ms_;
  response.generation = state_.generation();
  clear_pending();
  if (!port_.send_pc(response)) {
    state_.fault(now_ms);
  } else {
    success_ = true;
    success_ms_ = now_ms;
    success_generation_ = response.generation;
  }
  wipe(&response, sizeof(response));
}

void Controller::time_result(const TimeReply& reply, uint32_t now_ms) {
  reconcile(now_ms);
  if (pending_.kind != CommandKind::TIME || !dispatched_
      || reply.generation != request_generation_
      || !state_.finish_config_confirmation(reply.generation, now_ms)) return;
  rtc_ = reply.sample;
  if (!reply.sample.valid) {
    reject(Reason::RTC, now_ms);
    return;
  }
  const Frame response = ok_frame(pending_.id, pending_.kind);
  clear_pending();
  send(response, now_ms);
}

bool Controller::rtc_valid(uint32_t now_ms) const {
  return rtc_.valid && now_ms - rtc_.sample_ms < RTC_FRESH_MS;
}

Frame Controller::display(uint32_t now_ms) const {
  switch (state_.state()) {
    case State::UNPROVISIONED: return display_state("UNPROVISIONED");
    case State::LOCKED: return display_state("LOCKED");
    case State::PIN_ENTRY: return display_pin(state_.pin_count(), state_.selected_digit());
    case State::BLOCKED: {
      const auto seconds = state_.lockout_remaining_s(now_ms);
      // La vista sigue bloqueada hasta que TaskState confirme la escritura NVS.
      return display_block(seconds == 0 ? 1 : seconds);
    }
    case State::WAIT_CONFIRMATION: return display_state("CONFIRM");
    case State::HMAC_PROCESSING: return display_state("PROCESSING");
    case State::CONFIG:
      return display_state(state_.config_pending() ? "CONFIRM_CONFIG" : "CONFIG");
    case State::SHOW_TOTP:
      if (!state_.may_display_totp()) return display_state("PROCESSING");
      if (success_ && success_generation_ == state_.generation() && now_ms - success_ms_ < SUCCESS_MS) {
        return display_state("SUCCESS");
      }
      if (!rtc_valid(now_ms)) return display_error(Reason::RTC);
      if (totp_cached_ && cached_generation_ == state_.generation()
          && cached_.step == rtc_.epoch_s / TOTP_PERIOD_S) {
        return display_totp(cached_, TOTP_PERIOD_S - (rtc_.epoch_s % TOTP_PERIOD_S));
      }
      return display_state("PROCESSING");
    default:
      return display_error(storage_.status() == StorageStatus::ERROR ? Reason::STORAGE : Reason::INTERNAL);
  }
}

Rgb Controller::rgb(uint32_t now_ms) const { return state_.rgb(now_ms, rtc_valid(now_ms)); }

}  // namespace token
