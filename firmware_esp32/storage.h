#pragma once

#include "crypto.h"

namespace token {

constexpr size_t RECORD_SIZE = 108;
using RecordBlob = uint8_t[RECORD_SIZE];

struct Record {
  Key totp_key;
  Key hmac_key;
  PinSalt pin_salt;
  PinVerifier pin_verifier;
  uint16_t failed_attempts;
  uint16_t penalty_level;
  uint32_t lockout_seconds;
};

uint32_t record_crc32(const uint8_t* data, size_t size);
bool encode_record(const Record& record, RecordBlob& blob);
bool decode_record(const uint8_t* data, size_t size, Record& record);

enum class BlobStatus { FOUND, MISSING, CORRUPT, IO_ERROR };
enum class StorageStatus { NOT_LOADED, READY, UNPROVISIONED, ERROR };
enum class PinResult { VERIFIED, REJECTED, ERROR };

class BlobStore {
 public:
  virtual ~BlobStore() = default;
  virtual BlobStatus read(RecordBlob& blob) = 0;
  virtual bool write(const RecordBlob& blob) = 0;
};

// Una instancia por arranque, de uso exclusivo del futuro TaskState.
class Storage {
 public:
  explicit Storage(BlobStore& store) : store_(store) {}
  Storage(const Storage&) = delete;
  Storage& operator=(const Storage&) = delete;

  StorageStatus load();
  StorageStatus status() const { return status_; }
  const Record* record() const;
  bool provision_initial(const Record& record);
  bool reserve_pin_attempt();
  // Solo para el resultado criptográfico de la reserva en curso.
  PinResult finish_pin_attempt(bool matches);
  // El dueño comprueba antes que venció el período con reloj monotónico.
  bool expire_penalty();

 private:
  bool persist(const Record& next);
  void fail();

  BlobStore& store_;
  Record record_ = {};
  StorageStatus status_ = StorageStatus::NOT_LOADED;
  bool attempt_pending_ = false;
};

}  // namespace token
