#include "protocol.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace token {
namespace {

struct Field {
  const char* data;
  size_t size;
};

bool equals(Field field, const char* value) {
  return field.size == strlen(value) && memcmp(field.data, value, field.size) == 0;
}

Field next_field(const char*& position, const char* end) {
  const char* begin = position;
  while (position != end && *position != ',') ++position;
  const Field field{begin, static_cast<size_t>(position - begin)};
  if (position != end) ++position;
  return field;
}

int8_t hex_digit(char digit) {
  if (digit >= '0' && digit <= '9') return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  return -1;
}

template<size_t N>
bool decode_hex(Field field, uint8_t (&bytes)[N]) {
  if (field.size != 2 * N) return false;
  for (size_t i = 0; i < N; ++i) {
    const int8_t high = hex_digit(field.data[2 * i]);
    const int8_t low = hex_digit(field.data[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    bytes[i] = (high << 4) | low;
  }
  return true;
}

template<size_t N>
void encode_hex(const uint8_t (&bytes)[N], char (&hex)[2 * N + 1]) {
  constexpr char DIGITS[] = "0123456789abcdef";
  for (size_t i = 0; i < N; ++i) {
    hex[2 * i] = DIGITS[bytes[i] >> 4];
    hex[2 * i + 1] = DIGITS[bytes[i] & 0x0f];
  }
  hex[2 * N] = '\0';
}

bool decode_epoch(Field field, uint64_t& epoch_s) {
  if (field.size == 0 || field.size > 10) return false;
  for (size_t i = 0; i < field.size; ++i) {
    const char digit = field.data[i];
    if (digit < '0' || digit > '9') return false;
    epoch_s = 10 * epoch_s + (digit - '0');
  }
  return epoch_s >= RTC_MIN_EPOCH_S && epoch_s <= RTC_MAX_EPOCH_S;
}

Reason parse_line(const char* line, size_t size, bool bad_frame, Command& command) {
  const char* const end = line + size;
  const char* position = line;
  const auto verb = next_field(position, end);
  const auto id = next_field(position, end);
  const bool id_valid = decode_hex(id, command.id);
  if (!id_valid) wipe(command.id, sizeof(command.id));
  if (bad_frame || verb.size == 0 || id.size == 0) return Reason::BAD_FRAME;
  if (!id_valid) return Reason::BAD_ARG;

  Field args[4] = {};
  size_t count = 0;
  while (position != end || (size != 0 && end[-1] == ',')) {
    if (count == 4) return Reason::BAD_FRAME;
    const bool trailing = position == end;
    args[count++] = next_field(position, end);
    if (trailing) break;
  }

  if (equals(verb, "HELLO") || equals(verb, "STATUS")) {
    if (count != 0) return Reason::BAD_FRAME;
    command.kind = equals(verb, "HELLO") ? CommandKind::HELLO : CommandKind::STATUS;
  } else if (equals(verb, "AUTH")) {
    if (count != 1) return Reason::BAD_FRAME;
    if (!decode_hex(args[0], command.nonce)) return Reason::BAD_ARG;
    command.kind = CommandKind::AUTH;
  } else if (equals(verb, "TIME")) {
    if (count != 1) return Reason::BAD_FRAME;
    if (!decode_epoch(args[0], command.epoch_s)) return Reason::BAD_ARG;
    command.kind = CommandKind::TIME;
  } else if (equals(verb, "PROVISION")) {
    if (count != 4) return Reason::BAD_FRAME;
    if (!decode_hex(args[0], command.record.totp_key)
        || !decode_hex(args[1], command.record.hmac_key)
        || !decode_hex(args[2], command.record.pin_salt)
        || !decode_hex(args[3], command.record.pin_verifier)) return Reason::BAD_ARG;
    RecordBlob bytes;
    const bool valid = encode_record(command.record, bytes);
    wipe(bytes, sizeof(bytes));
    if (!valid) return Reason::BAD_ARG;
    command.kind = CommandKind::PROVISION;
  } else {
    return Reason::UNKNOWN_CMD;
  }
  return Reason::NONE;
}

Frame format(const char* pattern, ...) {
  Frame result = {};
  va_list args;
  va_start(args, pattern);
  const int count = vsnprintf(result.text, sizeof(result.text), pattern, args);
  va_end(args);
  if (count > 0 && static_cast<size_t>(count) < sizeof(result.text)) {
    result.size = static_cast<uint8_t>(count);
  }
  return result;
}

Frame identified(const RequestId& id, const char* verb, const char* value = nullptr) {
  char hex[17];
  encode_hex(id, hex);
  return value ? format("%s,%s,%s\n", verb, hex, value) : format("%s,%s\n", verb, hex);
}

}  // namespace

bool PcParser::push(uint8_t byte, Command& command) {
  if (byte != '\n') {
    if (saw_cr_) {
      bad_frame_ = true;
      if (size_ < MAX_PC_LINE) line_[size_++] = '\r';
    }
    if (byte == '\r') {
      saw_cr_ = true;
    } else if (size_ < MAX_PC_LINE) {
      saw_cr_ = false;
      if (byte < 33 || byte > 126) bad_frame_ = true;
      line_[size_++] = static_cast<char>(byte);
    } else {
      bad_frame_ = true;
    }
    return false;
  }
  command = {};
  command.error = parse_line(line_, size_, bad_frame_, command);
  if (command.error != Reason::NONE) {
    wipe(command.nonce, sizeof(command.nonce));
    wipe(&command.record, sizeof(command.record));
  }
  wipe(line_, size_);
  size_ = 0;
  bad_frame_ = false;
  saw_cr_ = false;
  return true;
}

bool DisplayHeartbeat::due(const Frame& frame, uint32_t now_ms) const {
  return frame.size && (frame.size != previous_.size
      || memcmp(frame.text, previous_.text, frame.size) != 0
      || now_ms - sent_ms_ >= DISPLAY_HEARTBEAT_MS);
}

void DisplayHeartbeat::sent(const Frame& frame, uint32_t now_ms) {
  previous_ = frame;
  sent_ms_ = now_ms;
}

const char* reason_name(Reason reason) {
  switch (reason) {
    case Reason::BAD_FRAME: return "BAD_FRAME";
    case Reason::BAD_ARG: return "BAD_ARG";
    case Reason::UNKNOWN_CMD: return "UNKNOWN_CMD";
    case Reason::LOCKED: return "LOCKED";
    case Reason::BLOCKED: return "BLOCKED";
    case Reason::BUSY: return "BUSY";
    case Reason::DENIED: return "DENIED";
    case Reason::TIMEOUT: return "TIMEOUT";
    case Reason::CANCELLED: return "CANCELLED";
    case Reason::NOT_CONFIG: return "NOT_CONFIG";
    case Reason::ALREADY_PROVISIONED: return "ALREADY_PROVISIONED";
    case Reason::RTC: return "RTC";
    case Reason::STORAGE: return "STORAGE";
    case Reason::CRYPTO: return "CRYPTO";
    default: return "INTERNAL";
  }
}

Frame error_frame(const RequestId& id, Reason reason) { return identified(id, "ERR", reason_name(reason)); }
Frame hello_frame(const RequestId& id) { return identified(id, "HELLO", "1"); }
Frame pending_frame(const RequestId& id) { return identified(id, "PENDING"); }
Frame ok_frame(const RequestId& id, CommandKind kind) {
  return identified(id, "OK", kind == CommandKind::TIME ? "TIME" : "PROVISION");
}

Frame status_frame(const RequestId& id, const char* state, bool rtc_valid) {
  char hex[17];
  encode_hex(id, hex);
  return format("STATUS,%s,%s,%u\n", hex, state, static_cast<unsigned>(rtc_valid));
}

Frame mac_frame(const RequestId& id, const Sha1Mac& mac) {
  char hex[41];
  encode_hex(mac, hex);
  const Frame result = identified(id, "MAC", hex);
  wipe(hex, sizeof(hex));
  return result;
}

Frame display_state(const char* state) { return format("STATE,%s\n", state); }
Frame display_error(Reason reason) { return format("ERR,%s\n", reason_name(reason)); }
Frame display_pin(uint8_t count, uint8_t digit) {
  return format("PIN,%u,%u\n", static_cast<unsigned>(count), static_cast<unsigned>(digit));
}
Frame display_block(uint32_t seconds) { return format("BLOCK,%lu\n", static_cast<unsigned long>(seconds)); }
Frame display_totp(const TotpCode& code, uint8_t remaining_s) {
  return format("TOTP,%.6s,%u\n", code.code, static_cast<unsigned>(remaining_s));
}

}  // namespace token
