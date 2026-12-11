#pragma once

#include "storage.h"

namespace token {

using RequestId = uint8_t[8];
using Nonce = uint8_t[16];

enum class CommandKind { INVALID, HELLO, STATUS, AUTH, TIME, PROVISION };
enum class Reason {
  NONE, BAD_FRAME, BAD_ARG, UNKNOWN_CMD, LOCKED, BLOCKED, BUSY, DENIED,
  TIMEOUT, CANCELLED, NOT_CONFIG, ALREADY_PROVISIONED, RTC, STORAGE, CRYPTO, INTERNAL,
};

struct Command {
  CommandKind kind;
  Reason error;
  RequestId id;
  Nonce nonce;
  uint32_t received_ms;
  uint64_t epoch_s;
  Record record;
};

struct Frame {
  char text[MAX_DISPLAY_LINE + 2];  // LF y NUL.
  uint8_t size;
};

class PcParser {
 public:
  // Entrega un comando o un error solo al cerrar la línea con LF.
  bool push(uint8_t byte, Command& command);
  void invalidate() { bad_frame_ = true; }

 private:
  char line_[MAX_PC_LINE + 1] = {};
  uint16_t size_ = 0;
  bool bad_frame_ = false;
  bool saw_cr_ = false;
};

class DisplayHeartbeat {
 public:
  bool due(const Frame& frame, uint32_t now_ms) const;
  void sent(const Frame& frame, uint32_t now_ms);

 private:
  Frame previous_ = {};
  uint32_t sent_ms_ = 0;
};

const char* reason_name(Reason reason);
Frame error_frame(const RequestId& id, Reason reason);
Frame hello_frame(const RequestId& id);
Frame status_frame(const RequestId& id, const char* state, bool rtc_valid);
Frame pending_frame(const RequestId& id);
Frame ok_frame(const RequestId& id, CommandKind kind);
Frame mac_frame(const RequestId& id, const Sha1Mac& mac);
Frame display_state(const char* state);
Frame display_error(Reason reason);
Frame display_pin(uint8_t count, uint8_t digit);
Frame display_block(uint32_t seconds);
Frame display_totp(const TotpCode& code, uint8_t remaining_s);

}  // namespace token
