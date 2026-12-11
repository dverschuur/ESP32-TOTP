#include <cassert>
#include <cstring>
#include <initializer_list>

#include "input.h"
#include "state_machine.h"

using namespace token;

namespace {

class NvsMemory final : public BlobStore {
 public:
  BlobStatus read(RecordBlob& value) override {
    std::memcpy(value, blob, sizeof(value));
    return status;
  }
  bool write(const RecordBlob& value) override {
    if (fail) return false;
    std::memcpy(blob, value, sizeof(blob));
    status = BlobStatus::FOUND;
    return true;
  }

  RecordBlob blob = {};
  BlobStatus status = BlobStatus::MISSING;
  bool fail = false;
};

void provision_fixture(NvsMemory& nvs) {
  Record record = {};
  std::memcpy(record.totp_key, "12345678901234567890", KEY_SIZE);
  for (uint8_t i = 0; i < KEY_SIZE; ++i) record.hmac_key[i] = i;
  const char pin[] = {'0', '0', '0', '0'};
  assert(derive_pin(pin, record.pin_salt, record.pin_verifier));
  assert(encode_record(record, nvs.blob));
  nvs.status = BlobStatus::FOUND;
}

void send(StateMachine& machine, InputKind kind, uint32_t now_ms, int8_t steps = 0) {
  machine.input({kind, now_ms, steps}, now_ms);
}

PinJob enter_pin(StateMachine& machine, uint32_t now_ms, bool correct) {
  send(machine, InputKind::ENCODER_PRESS, now_ms);
  assert(machine.state() == State::PIN_ENTRY && machine.pin_count() == 0);
  if (!correct) {
    send(machine, InputKind::TURN, now_ms, -1);
    assert(machine.selected_digit() == 9);
    send(machine, InputKind::TURN, now_ms, 2);
    assert(machine.selected_digit() == 1);
  }
  for (uint8_t digit = 0; digit < PIN_LENGTH; ++digit) {
    send(machine, InputKind::ENCODER_RELEASE, now_ms);
    send(machine, InputKind::ENCODER_PRESS, now_ms);
  }
  PinJob job;
  assert(machine.take_pin_job(job));
  return job;
}

void enter_and_finish(StateMachine& machine, uint32_t now_ms, bool correct) {
  const PinJob job = enter_pin(machine, now_ms, correct);
  const auto result = check_pin(job);
  assert(result == (correct ? PinCheck::MATCH : PinCheck::MISMATCH));
  machine.finish_pin(job.generation, result, now_ms);
}

void penalties() {
  NvsMemory nvs;
  provision_fixture(nvs);
  Storage storage(nvs);
  StateMachine machine(storage);
  uint32_t now_ms = UINT32_MAX - 20;
  machine.boot(now_ms, false, false);
  assert(machine.state() == State::LOCKED && machine.rgb(now_ms, true) == Rgb::RED);
  for (const uint32_t seconds : {30U, 60U, 120U, 240U, 300U, 300U}) {
    for (unsigned failure = 0; failure < 3; ++failure) {
      enter_and_finish(machine, now_ms, false);
    }
    assert(machine.state() == State::BLOCKED);
    assert(machine.lockout_remaining_s(now_ms) == seconds);
    assert(machine.rgb(now_ms, true) == Rgb::RED && machine.rgb(now_ms + 250, true) == Rgb::OFF);
    send(machine, InputKind::ENCODER_PRESS, now_ms);
    assert(machine.state() == State::BLOCKED);
    Storage rebooted_storage(nvs);
    StateMachine rebooted(rebooted_storage);
    rebooted.boot(50, false, false);
    assert(rebooted.lockout_remaining_s(50) == seconds);
    assert(rebooted.lockout_remaining_s(51) == seconds);
    now_ms += seconds * 1000;
    machine.tick(now_ms - 1);
    assert(machine.state() == State::BLOCKED && machine.lockout_remaining_s(now_ms - 1) == 1);
    machine.tick(now_ms);
    assert(machine.state() == State::LOCKED);
  }
  enter_and_finish(machine, now_ms, false);
  enter_and_finish(machine, now_ms, false);
  enter_and_finish(machine, now_ms, true);
  assert(machine.state() == State::SHOW_TOTP && machine.rgb(now_ms, true) == Rgb::GREEN);
  assert(storage.record()->penalty_level == 0 && storage.record()->failed_attempts == 0);
}

void persistence_failure_and_cancel() {
  NvsMemory nvs;
  provision_fixture(nvs);
  Storage storage(nvs);
  StateMachine machine(storage);
  machine.boot(0, false, false);
  send(machine, InputKind::ENCODER_PRESS, 1);
  send(machine, InputKind::ENCODER_PRESS, 2);
  assert(machine.pin_count() == 1 && machine.rgb(2, true) == Rgb::YELLOW);
  send(machine, InputKind::CANCEL_PRESS, 3);
  assert(machine.state() == State::LOCKED && machine.pin_count() == 0);
  send(machine, InputKind::CANCEL_RELEASE, 4);
  const PinJob canceled = enter_pin(machine, 10, true);
  send(machine, InputKind::CANCEL_PRESS, 11);
  machine.finish_pin(canceled.generation, PinCheck::MATCH, 12);
  assert(machine.state() == State::LOCKED && storage.record()->failed_attempts == 1);
  send(machine, InputKind::CANCEL_RELEASE, 13);
  const PinJob pending = enter_pin(machine, 15, true);
  nvs.fail = true;
  machine.finish_pin(pending.generation, PinCheck::MATCH, 16);
  assert(machine.state() == State::ERROR);

  NvsMemory failed;
  failed.status = BlobStatus::CORRUPT;
  Storage corrupt(failed);
  StateMachine rejected(corrupt);
  rejected.boot(0, false, false);
  assert(rejected.state() == State::ERROR && !rejected.request_auth(1));
}

void presence_and_totp() {
  NvsMemory nvs;
  provision_fixture(nvs);
  Storage storage(nvs);
  StateMachine machine(storage);
  machine.boot(0, false, false);
  TotpCode code;
  const RtcSnapshot snapshot{59, true, 0};
  assert(!machine.totp(snapshot, 1, code) && !machine.request_auth(2));
  enter_and_finish(machine, 3, true);
  assert(machine.totp(snapshot, 4, code) && std::strcmp(code.code, "287082") == 0);
  assert(!machine.totp({59, false, 0}, 5, code) && code.code[0] == '\0');

  send(machine, InputKind::CONFIRM_PRESS, 6);
  assert(machine.request_auth(7));
  assert(!machine.totp(snapshot, 8, code));
  send(machine, InputKind::CONFIRM_PRESS, 8);
  assert(machine.state() == State::WAIT_CONFIRMATION);
  send(machine, InputKind::CONFIRM_RELEASE, 9);
  send(machine, InputKind::CONFIRM_PRESS, 10);
  assert(machine.state() == State::HMAC_PROCESSING);
  assert(machine.finish_auth(machine.generation(), 11));
  send(machine, InputKind::CONFIRM_RELEASE, 12);

  assert(machine.request_auth(20));
  machine.input({InputKind::CONFIRM_PRESS, 19}, 21);
  assert(machine.state() == State::WAIT_CONFIRMATION);
  send(machine, InputKind::CONFIRM_RELEASE, 22);
  send(machine, InputKind::CONFIRM_PRESS, 20 + CONFIRM_TIMEOUT_MS);
  assert(machine.state() == State::SHOW_TOTP);
  send(machine, InputKind::CONFIRM_RELEASE, 21 + CONFIRM_TIMEOUT_MS);
  // Una solicitud serial futura tampoco extenderá la sesión.
  machine.tick(10 + SESSION_IDLE_MS);
  assert(machine.state() == State::LOCKED && !machine.totp(snapshot, 11 + SESSION_IDLE_MS, code));

  enter_and_finish(machine, 12 + SESSION_IDLE_MS, true);
  assert(machine.request_auth(13 + SESSION_IDLE_MS));
  send(machine, InputKind::CONFIRM_PRESS, 14 + SESSION_IDLE_MS);
  const uint32_t obsolete = machine.generation();
  assert(machine.state() == State::HMAC_PROCESSING);
  send(machine, InputKind::CANCEL_PRESS, 15 + SESSION_IDLE_MS);
  assert(!machine.finish_auth(obsolete, 16 + SESSION_IDLE_MS) && machine.state() == State::LOCKED);
}

void configuration() {
  NvsMemory nvs;
  Storage storage(nvs);
  StateMachine machine(storage);
  machine.boot(10, true, true);
  assert(machine.state() == State::UNPROVISIONED);
  machine.tick(3009);
  assert(machine.state() == State::UNPROVISIONED);
  machine.tick(3010);
  assert(machine.state() == State::CONFIG && !machine.request_auth(3011));
  send(machine, InputKind::CANCEL_RELEASE, 3012);
  send(machine, InputKind::CANCEL_PRESS, 3013);
  assert(machine.state() == State::UNPROVISIONED);

  Storage unprovisioned(nvs);
  StateMachine interrupted(unprovisioned);
  interrupted.boot(0, true, true);
  send(interrupted, InputKind::CONFIRM_RELEASE, CONFIG_HOLD_MS - 1);
  interrupted.tick(CONFIG_HOLD_MS + 10);
  assert(interrupted.state() == State::UNPROVISIONED);

  provision_fixture(nvs);
  Storage provisioned(nvs);
  StateMachine session(provisioned);
  session.boot(0, false, false);
  enter_and_finish(session, 1, true);
  send(session, InputKind::CONFIRM_PRESS, 2);
  send(session, InputKind::CANCEL_PRESS, 3);
  TotpCode code;
  assert(!session.totp({59, true, 0}, 4, code));
  session.tick(3 + CONFIG_HOLD_MS);
  assert(session.state() == State::CONFIG);
  session.tick(3 + CONFIG_HOLD_MS + SESSION_IDLE_MS);
  assert(session.state() == State::LOCKED);
}

void adapter() {
  gpio_levels.fill(HIGH);
  Input controls;
  controls.begin(0);
  InputEvent events[4];
  assert(!controls.confirm_held() && !controls.cancel_held());
  gpio_levels[CONFIRM_PIN] = LOW;
  clock_ms = 5;
  assert(controls.poll(clock_ms, events) == 0);
  gpio_levels[CONFIRM_PIN] = HIGH;
  clock_ms = 10;
  assert(controls.poll(clock_ms, events) == 0);
  gpio_levels[CONFIRM_PIN] = LOW;
  for (clock_ms = 15; clock_ms < 35; clock_ms += 5) {
    assert(controls.poll(clock_ms, events) == 0);
  }
  assert(controls.poll(clock_ms, events) == 1 && events[0].kind == InputKind::CONFIRM_PRESS);
  assert(events[0].at_ms == 15);
  clock_ms += 50;
  assert(controls.poll(clock_ms, events) == 0);
  gpio_levels[CONFIRM_PIN] = HIGH;
  clock_ms += 5;
  assert(controls.poll(clock_ms, events) == 0);
  clock_ms += 20;
  assert(controls.poll(clock_ms, events) == 1 && events[0].kind == InputKind::CONFIRM_RELEASE);

  RotaryEncoder::directed_step = 1;
  assert(controls.poll(++clock_ms, events) == 1 && events[0].steps == 1);
  RotaryEncoder::directed_step = -1;
  assert(controls.poll(++clock_ms, events) == 1 && events[0].steps == -1);
  begin_rgb();
  show_rgb(Rgb::YELLOW);
  assert(gpio_levels[RGB_RED] == HIGH && gpio_levels[RGB_GREEN] == HIGH
         && gpio_levels[RGB_BLUE] == LOW);
}

}  // namespace

int main(int argc, char** argv) {
  assert(argc == 2);
  if (std::strcmp(argv[1], "penalties") == 0) penalties();
  else if (std::strcmp(argv[1], "pin") == 0) persistence_failure_and_cancel();
  else if (std::strcmp(argv[1], "auth") == 0) presence_and_totp();
  else if (std::strcmp(argv[1], "config") == 0) configuration();
  else if (std::strcmp(argv[1], "input") == 0) adapter();
  else return 1;
}
