#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "crypto.h"
#include "rtc.h"
#include "rtc_wire.h"
#include "storage.h"

using namespace token;

namespace {

void print_hex(const uint8_t* data, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    std::printf("%02x", static_cast<unsigned>(data[i]));
  }
  std::puts("");
}

void crypto_fixture() {
  Key key;
  std::memset(key, 0x0B, sizeof(key));
  const uint8_t message[] = "Hi There";
  Sha1Mac mac;
  assert(hmac_sha1(key, message, sizeof(message) - 1, mac));
  print_hex(mac, sizeof(mac));

  uint8_t id[8];
  uint8_t nonce[16];
  for (uint8_t i = 0; i < sizeof(key); ++i) key[i] = i;
  for (uint8_t i = 0; i < sizeof(id); ++i) id[i] = i;
  for (uint8_t i = 0; i < sizeof(nonce); ++i) nonce[i] = i + sizeof(id);
  assert(auth_mac(key, id, nonce, mac));
  print_hex(mac, sizeof(mac));
  Sha1Mac other;
  ++nonce[15];
  assert(auth_mac(key, id, nonce, other));
  assert(!constant_equal(mac, other, sizeof(mac)));
  assert(constant_equal(mac, mac, sizeof(mac)));

  PinSalt salt;
  for (uint8_t i = 0; i < sizeof(salt); ++i) salt[i] = i;
  const char pin[] = {'0', '1', '2', '3'};
  const char invalid[] = {'0', '1', '2', 'x'};
  PinVerifier verifier;
  assert(derive_pin(pin, salt, verifier));
  print_hex(verifier, sizeof(verifier));
  assert(!derive_pin(invalid, salt, verifier));
  const PinVerifier zeros = {};
  assert(constant_equal(verifier, zeros, sizeof(verifier)));

  std::memcpy(key, "12345678901234567890", sizeof(key));
  constexpr uint64_t epochs[] = {
      59, 1111111109, 1111111111, 1234567890, 2000000000, 20000000000,
      0, 60, UINT64_MAX,
  };
  TotpCode result;
  for (const uint64_t epoch_s : epochs) {
    assert(generate_totp(key, {epoch_s, true, 0}, result));
    std::printf("%s %llu %u\n", result.code, static_cast<unsigned long long>(result.step),
                static_cast<unsigned>(result.remaining_s));
  }
  assert(!generate_totp(key, {59, false, 0}, result));
  assert(result.code[0] == '\0' && result.step == 0 && result.remaining_s == 0);
}

Record public_record() {
  Record record = {};
  for (uint8_t i = 0; i < KEY_SIZE; ++i) {
    record.totp_key[i] = i;
    record.hmac_key[i] = KEY_SIZE + i;
  }
  for (uint8_t i = 0; i < PIN_SALT_SIZE; ++i) record.pin_salt[i] = i;
  for (uint8_t i = 0; i < PIN_VERIFIER_SIZE; ++i) record.pin_verifier[i] = i;
  return record;
}

void storage_fixture() {
  Record record = public_record();
  record.penalty_level = 3;
  record.lockout_seconds = 120;
  RecordBlob blob;
  assert(encode_record(record, blob));
  print_hex(blob, sizeof(blob));
}

class MemoryBlob final : public BlobStore {
 public:
  BlobStatus read(RecordBlob& output) override {
    std::memcpy(output, blob, sizeof(blob));
    return read_status;
  }

  bool write(const RecordBlob& data) override {
    ++writes;
    if (fail_write) return false;
    std::memcpy(blob, data, sizeof(blob));
    read_status = BlobStatus::FOUND;
    return true;
  }

  BlobStatus read_status = BlobStatus::MISSING;
  RecordBlob blob = {};
  unsigned writes = 0;
  bool fail_write = false;
};

void rejected_attempt(Storage& storage) {
  assert(storage.reserve_pin_attempt());
  assert(!storage.reserve_pin_attempt());
  assert(storage.finish_pin_attempt(false) == PinResult::REJECTED);
}

void assert_invalid_blob(const RecordBlob& valid, size_t offset, uint8_t value) {
  RecordBlob invalid;
  std::memcpy(invalid, valid, sizeof(invalid));
  invalid[offset] = value;
  const uint32_t crc = record_crc32(invalid, RECORD_SIZE - 4);
  for (size_t i = 0; i < 4; ++i) invalid[RECORD_SIZE - 4 + i] = crc >> (8 * i);
  Record result;
  assert(!decode_record(invalid, sizeof(invalid), result));
}

void storage_test() {
  const Record fixture = public_record();
  MemoryBlob backend;
  Storage initial(backend);
  assert(initial.load() == StorageStatus::UNPROVISIONED);
  assert(initial.record() == nullptr && !initial.reserve_pin_attempt());
  assert(initial.finish_pin_attempt(true) == PinResult::ERROR);
  assert(initial.provision_initial(fixture) && backend.writes == 1);
  assert(!initial.provision_initial(fixture));

  Record decoded;
  RecordBlob roundtrip;
  assert(decode_record(backend.blob, sizeof(backend.blob), decoded));
  assert(encode_record(decoded, roundtrip));
  assert(std::memcmp(backend.blob, roundtrip, sizeof(roundtrip)) == 0);
  assert(!decode_record(roundtrip, sizeof(roundtrip) - 1, decoded));
  assert_invalid_blob(roundtrip, 0, 0);    // magic
  assert_invalid_blob(roundtrip, 4, 2);    // versión
  assert_invalid_blob(roundtrip, 6, 0);    // flags
  assert_invalid_blob(roundtrip, 7, 1);    // bit reservado
  assert_invalid_blob(roundtrip, 96, 3);   // contador
  assert_invalid_blob(roundtrip, 98, 6);   // nivel
  assert_invalid_blob(roundtrip, 100, 30); // bloqueo incoherente con nivel 0
  Record bad_keys = fixture;
  std::memcpy(bad_keys.hmac_key, bad_keys.totp_key, KEY_SIZE);
  assert(!encode_record(bad_keys, roundtrip));
  std::memset(bad_keys.hmac_key, 0, KEY_SIZE);
  assert(!encode_record(bad_keys, roundtrip));

  // Dos reinicios entre la reserva persistida y la conclusión criptográfica.
  assert(initial.reserve_pin_attempt());
  Storage reboot(backend);
  assert(reboot.load() == StorageStatus::READY && reboot.record()->failed_attempts == 1);
  assert(reboot.finish_pin_attempt(true) == PinResult::ERROR);
  rejected_attempt(reboot);
  assert(reboot.reserve_pin_attempt());
  Storage after_cut(backend);
  assert(after_cut.load() == StorageStatus::READY);
  assert(after_cut.record()->lockout_seconds == 30 && after_cut.record()->penalty_level == 1);
  assert(!after_cut.reserve_pin_attempt());
  assert(after_cut.expire_penalty() && after_cut.record()->penalty_level == 1);

  for (const uint32_t duration : {60U, 120U, 240U, 300U, 300U}) {
    for (unsigned i = 0; i < 3; ++i) rejected_attempt(after_cut);
    assert(after_cut.record()->lockout_seconds == duration);
    assert(after_cut.expire_penalty());
  }
  assert(after_cut.record()->penalty_level == 5);
  rejected_attempt(after_cut);
  rejected_attempt(after_cut);
  assert(after_cut.reserve_pin_attempt());
  assert(!after_cut.expire_penalty());
  assert(after_cut.finish_pin_attempt(true) == PinResult::VERIFIED);
  assert(after_cut.record()->penalty_level == 0 && after_cut.record()->lockout_seconds == 0);
  assert(after_cut.record()->failed_attempts == 0);

  rejected_attempt(after_cut);
  rejected_attempt(after_cut);
  assert(after_cut.reserve_pin_attempt());
  backend.fail_write = true;
  assert(after_cut.finish_pin_attempt(true) == PinResult::ERROR);
  assert(after_cut.load() == StorageStatus::ERROR && after_cut.record() == nullptr);
  Storage blocked(backend);
  assert(blocked.load() == StorageStatus::READY && blocked.record()->lockout_seconds == 30);
  assert(!blocked.expire_penalty() && blocked.status() == StorageStatus::ERROR);

  MemoryBlob failed;
  Storage no_write(failed);
  assert(no_write.load() == StorageStatus::UNPROVISIONED);
  assert(no_write.provision_initial(fixture));
  failed.fail_write = true;
  assert(!no_write.reserve_pin_attempt() && no_write.status() == StorageStatus::ERROR);
  assert(no_write.finish_pin_attempt(true) == PinResult::ERROR);
  MemoryBlob recovery;
  Storage provision_fail(recovery);
  assert(provision_fail.load() == StorageStatus::UNPROVISIONED);
  recovery.fail_write = true;
  assert(!provision_fail.provision_initial(fixture) && recovery.writes == 1);
  assert(provision_fail.status() == StorageStatus::ERROR);

  backend.blob[10] ^= 1;
  for (const auto fault : {BlobStatus::FOUND, BlobStatus::CORRUPT, BlobStatus::IO_ERROR}) {
    backend.read_status = fault;
    Storage unusable(backend);
    assert(unusable.load() == StorageStatus::ERROR && unusable.record() == nullptr);
    assert(!unusable.provision_initial(fixture));
  }
}

class FakeRtcBus final : public RtcBus {
 public:
  enum class Fault { NONE, NACK, TIMEOUT, SHORT_READ };

  bool read(uint8_t reg, uint8_t* data, size_t size) override {
    if (++operation == fail_at) {
      if (fault == Fault::SHORT_READ) std::memset(data, 0, size - 1);
      return false;
    }
    assert((reg == 0 && size == sizeof(time)) || (reg == 15 && size == 1));
    if (reg == 0) {
      std::memcpy(data, time, size);
    } else {
      *data = status;
    }
    return true;
  }

  bool write(uint8_t reg, const uint8_t* data, size_t size) override {
    if (++operation == fail_at) return false;
    assert((reg == 0 && size == sizeof(time)) || (reg == 15 && size == 1));
    if (reg == 0) {
      if (!ignore_time_write) std::memcpy(time, data, size);
      if (next_second != 0) time[0] = next_second;
    } else if (!ignore_status_write) {
      status = *data;
    }
    return true;
  }

  uint8_t time[7] = {0, 0, 0, 7, 1, 1, 0};
  uint8_t status = 0;
  unsigned operation = 0;
  unsigned fail_at = 0;
  Fault fault = Fault::NONE;
  bool ignore_time_write = false;
  bool ignore_status_write = false;
  uint8_t next_second = 0;
};

void assert_clock_invalid(const RtcSnapshot& sample) {
  const Key fixture = {};
  TotpCode code = {};
  assert(!sample.valid && sample.epoch_s == 0);
  assert(!generate_totp(fixture, sample, code) && code.code[0] == '\0');
}

void rtc_test() {
  FakeRtcBus bus;
  Rtc rtc(bus);
  const auto first = rtc.sample(UINT32_MAX);
  assert(first.valid && first.epoch_s == RTC_MIN_EPOCH_S && first.sample_ms == UINT32_MAX);
  assert(rtc.sample(0).sample_ms == 0);

  bus.status = 0x80;
  assert_clock_invalid(rtc.sample(1));
  bus.status = 0;
  for (const uint8_t invalid : {0x1A, 0x60, 0x80}) {
    bus.time[0] = invalid;
    assert_clock_invalid(rtc.sample(1));
  }
  bus.time[0] = 0;
  bus.time[4] = 0x30;
  bus.time[5] = 2;
  assert_clock_invalid(rtc.sample(1));
  bus.time[4] = 0x29;
  assert(rtc.sample(1).valid);  // Año 2000 bisiesto.
  bus.time[6] = 1;
  assert_clock_invalid(rtc.sample(1));
  bus.time[6] = 0;
  bus.time[5] = 0x82;
  assert_clock_invalid(rtc.sample(1));
  bus.time[4] = 1;
  bus.time[5] = 1;
  bus.time[2] = 0x52;
  assert(rtc.sample(1).epoch_s == RTC_MIN_EPOCH_S);
  bus.time[2] = 0x72;
  assert(rtc.sample(1).epoch_s == RTC_MIN_EPOCH_S + 12 * 3600);
  bus.time[2] = 0x40;
  assert_clock_invalid(rtc.sample(1));
  bus.time[2] = 0;

  for (const auto fault : {FakeRtcBus::Fault::NACK, FakeRtcBus::Fault::TIMEOUT,
                           FakeRtcBus::Fault::SHORT_READ}) {
    bus.fault = fault;
    for (const unsigned read : {1U, 2U}) {
      bus.fail_at = bus.operation + read;
      assert_clock_invalid(rtc.sample(1));
      assert(rtc.sample(2).valid);
    }
  }

  const unsigned before = bus.operation;
  assert_clock_invalid(rtc.adjust(RTC_MIN_EPOCH_S - 1, 2));
  assert_clock_invalid(rtc.adjust(RTC_MAX_EPOCH_S + 1, 2));
  assert(bus.operation == before);
  bus.status = 0x88;
  const auto adjusted = rtc.adjust(RTC_MAX_EPOCH_S, 3);
  assert(adjusted.valid && adjusted.epoch_s == RTC_MAX_EPOCH_S && bus.status == 0x08);
  assert(rtc.sample(4).valid);

  // Fallo en escritura, lectura de estado, borrado de OSF o readback.
  for (const unsigned operation : {1U, 2U, 3U, 4U, 5U}) {
    FakeRtcBus faulty;
    faulty.status = 0x80;
    faulty.fail_at = operation;
    faulty.fault = FakeRtcBus::Fault::NACK;
    Rtc recovering(faulty);
    assert_clock_invalid(recovering.adjust(RTC_MIN_EPOCH_S + 5, 0));
    assert_clock_invalid(recovering.sample(1));
    assert(recovering.adjust(RTC_MIN_EPOCH_S + 5, 2).valid);
  }
  bus.ignore_status_write = true;
  bus.status = 0x80;
  assert_clock_invalid(rtc.adjust(RTC_MIN_EPOCH_S, 0));
  bus.ignore_status_write = false;
  bus.status = 0;
  bus.ignore_time_write = true;
  assert_clock_invalid(rtc.adjust(RTC_MIN_EPOCH_S + 60, 0));
  assert_clock_invalid(rtc.sample(1));
  bus.ignore_time_write = false;
  bus.next_second = 2;
  assert(rtc.adjust(RTC_MIN_EPOCH_S, 0).valid);
  bus.next_second = 3;
  assert_clock_invalid(rtc.adjust(RTC_MIN_EPOCH_S, 0));
}

void wire_test() {
  TwoWire wire;
  WireRtcBus bus(wire);
  wire.begin_ok = false;
  assert(!bus.begin());
  wire.begin_ok = true;
  wire.detected = false;
  assert(!bus.begin() && wire.timeout_ms == RTC_BUS_TIMEOUT_MS);
  wire.detected = true;
  assert(bus.begin());

  uint8_t data[2] = {};
  wire.received = 2;
  wire.next_byte = 0x23;
  assert(bus.read(0, data, sizeof(data)));
  assert(data[0] == 0x23 && data[1] == 0x23 && wire.selected_reg == 0);
  wire.received = 1;
  assert(!bus.read(0, data, sizeof(data)));
  wire.received = 0;  // Wire devuelve cero ante NACK o timeout combinados.
  assert(!bus.read(0, data, sizeof(data)));
  wire.received = 2;
  wire.next_byte = -1;
  assert(!bus.read(0, data, sizeof(data)));
  wire.reg_size = 0;
  const unsigned requests = wire.requests;
  assert(!bus.read(0, data, sizeof(data)) && wire.sent_stop && wire.requests == requests);
  wire.reg_size = 1;
  assert(bus.write(15, data, 1) && wire.selected_reg == 15 && wire.sent_stop);
  wire.transmission_status = 2;
  assert(!bus.write(15, data, 1));
  wire.transmission_status = 5;
  assert(!bus.write(15, data, 1));
  wire.transmission_status = 0;
  wire.short_write = true;
  assert(!bus.write(15, data, 1));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) return 1;
  if (std::strcmp(argv[1], "crypto") == 0) {
    crypto_fixture();
  } else if (std::strcmp(argv[1], "storage_fixture") == 0) {
    storage_fixture();
  } else if (std::strcmp(argv[1], "storage") == 0) {
    storage_test();
  } else if (std::strcmp(argv[1], "rtc") == 0) {
    rtc_test();
  } else if (std::strcmp(argv[1], "wire") == 0) {
    wire_test();
  } else {
    return 1;
  }
  return 0;
}
