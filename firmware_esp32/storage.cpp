#include "storage.h"

#include <string.h>

namespace token {
namespace {

constexpr uint32_t MAGIC = 0x544F4B4E;
constexpr uint16_t VERSION = 1;
constexpr uint16_t FLAGS = 1;
constexpr uint32_t PENALTY_SECONDS[] = {0, 30, 60, 120, 240, 300};
constexpr uint16_t MAX_PENALTY_LEVEL = 5;
constexpr size_t CRC_OFFSET = 104;

uint32_t read_le(const uint8_t* bytes, size_t width) {
  uint32_t value = 0;
  for (size_t i = 0; i < width; ++i) {
    value |= static_cast<uint32_t>(bytes[i]) << (8 * i);
  }
  return value;
}

void write_le(uint8_t* bytes, size_t width, uint32_t value) {
  for (size_t i = 0; i < width; ++i) {
    bytes[i] = static_cast<uint8_t>(value);
    value >>= 8;
  }
}

bool useful_key(const Key& key) {
  for (uint8_t byte : key) {
    if (byte != key[0]) {
      return true;
    }
  }
  return false;
}

bool valid_record(const Record& record) {
  if (!useful_key(record.totp_key) || !useful_key(record.hmac_key)
      || constant_equal(record.totp_key, record.hmac_key, KEY_SIZE)
      || record.failed_attempts >= FAILS_PER_BLOCK
      || record.penalty_level > MAX_PENALTY_LEVEL) {
    return false;
  }
  return record.lockout_seconds == 0
      || (record.failed_attempts == 0
          && record.lockout_seconds == PENALTY_SECONDS[record.penalty_level]);
}

}  // namespace

uint32_t record_crc32(const uint8_t* data, size_t size) {
  uint32_t crc = 0xFFFFFFFF;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      const uint32_t mask = 0U - (crc & 1U);
      crc = (crc >> 1) ^ (0xEDB88320U & mask);
    }
  }
  return ~crc;
}

bool encode_record(const Record& record, RecordBlob& blob) {
  if (!valid_record(record)) {
    wipe(blob, sizeof(blob));
    return false;
  }
  write_le(blob, 4, MAGIC);
  write_le(blob + 4, 2, VERSION);
  write_le(blob + 6, 2, FLAGS);
  memcpy(blob + 8, record.totp_key, KEY_SIZE);
  memcpy(blob + 28, record.hmac_key, KEY_SIZE);
  memcpy(blob + 48, record.pin_salt, PIN_SALT_SIZE);
  memcpy(blob + 64, record.pin_verifier, PIN_VERIFIER_SIZE);
  write_le(blob + 96, 2, record.failed_attempts);
  write_le(blob + 98, 2, record.penalty_level);
  write_le(blob + 100, 4, record.lockout_seconds);
  write_le(blob + CRC_OFFSET, 4, record_crc32(blob, CRC_OFFSET));
  return true;
}

bool decode_record(const uint8_t* data, size_t size, Record& record) {
  wipe(&record, sizeof(record));
  if (size != RECORD_SIZE || read_le(data, 4) != MAGIC
      || read_le(data + 4, 2) != VERSION || read_le(data + 6, 2) != FLAGS
      || record_crc32(data, CRC_OFFSET) != read_le(data + CRC_OFFSET, 4)) {
    return false;
  }
  memcpy(record.totp_key, data + 8, KEY_SIZE);
  memcpy(record.hmac_key, data + 28, KEY_SIZE);
  memcpy(record.pin_salt, data + 48, PIN_SALT_SIZE);
  memcpy(record.pin_verifier, data + 64, PIN_VERIFIER_SIZE);
  record.failed_attempts = static_cast<uint16_t>(read_le(data + 96, 2));
  record.penalty_level = static_cast<uint16_t>(read_le(data + 98, 2));
  record.lockout_seconds = read_le(data + 100, 4);
  if (!valid_record(record)) {
    wipe(&record, sizeof(record));
    return false;
  }
  return true;
}

StorageStatus Storage::load() {
  if (status_ == StorageStatus::NOT_LOADED) {
    RecordBlob blob = {};
    const BlobStatus read_status = store_.read(blob);
    if (read_status == BlobStatus::MISSING) {
      status_ = StorageStatus::UNPROVISIONED;
    } else if (read_status == BlobStatus::FOUND && decode_record(blob, sizeof(blob), record_)) {
      status_ = StorageStatus::READY;
    } else {
      fail();
    }
    wipe(blob, sizeof(blob));
  }
  return status_;
}

const Record* Storage::record() const {
  return status_ == StorageStatus::READY ? &record_ : nullptr;
}

bool Storage::provision_initial(const Record& record) {
  return status_ == StorageStatus::UNPROVISIONED && record.failed_attempts == 0
      && record.penalty_level == 0 && record.lockout_seconds == 0 && persist(record);
}

bool Storage::reserve_pin_attempt() {
  if (status_ != StorageStatus::READY || attempt_pending_ || record_.lockout_seconds != 0) {
    return false;
  }
  Record next = record_;
  if (++next.failed_attempts == FAILS_PER_BLOCK) {
    next.failed_attempts = 0;
    if (next.penalty_level < MAX_PENALTY_LEVEL) {
      ++next.penalty_level;
    }
    next.lockout_seconds = PENALTY_SECONDS[next.penalty_level];
  }
  attempt_pending_ = persist(next);
  wipe(&next, sizeof(next));
  return attempt_pending_;
}

PinResult Storage::finish_pin_attempt(bool matches) {
  if (status_ != StorageStatus::READY || !attempt_pending_) {
    return PinResult::ERROR;
  }
  attempt_pending_ = false;
  if (!matches) {
    return PinResult::REJECTED;
  }
  Record next = record_;
  next.failed_attempts = 0;
  next.penalty_level = 0;
  next.lockout_seconds = 0;
  const bool committed = persist(next);
  wipe(&next, sizeof(next));
  return committed ? PinResult::VERIFIED : PinResult::ERROR;
}

bool Storage::expire_penalty() {
  if (status_ != StorageStatus::READY || attempt_pending_ || record_.lockout_seconds == 0) {
    return false;
  }
  Record next = record_;
  next.lockout_seconds = 0;
  const bool committed = persist(next);
  wipe(&next, sizeof(next));
  return committed;
}

bool Storage::persist(const Record& next) {
  RecordBlob blob;
  if (!encode_record(next, blob)) {
    return false;
  }
  const bool committed = store_.write(blob);
  wipe(blob, sizeof(blob));
  if (!committed) {
    fail();
    return false;
  }
  record_ = next;
  status_ = StorageStatus::READY;
  return true;
}

void Storage::fail() {
  wipe(&record_, sizeof(record_));
  attempt_pending_ = false;
  status_ = StorageStatus::ERROR;
}

}  // namespace token
