#pragma once

#include <stddef.h>

#include "config.h"

namespace token {

struct RtcSnapshot {
  uint64_t epoch_s;
  bool valid;
  uint32_t sample_ms;
};

namespace rtc_calendar {

struct Fields {
  uint16_t year;
  uint8_t month;
  uint8_t day;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
  uint8_t weekday;
};

bool to_epoch(const Fields& fields, uint64_t& epoch_s);
Fields from_epoch(uint64_t epoch_s);

}  // namespace rtc_calendar

class RtcBus {
 public:
  virtual ~RtcBus() = default;
  // Devuelve false ante NACK, timeout o cantidad distinta de size.
  virtual bool read(uint8_t reg, uint8_t* data, size_t size) = 0;
  virtual bool write(uint8_t reg, const uint8_t* data, size_t size) = 0;
};

// El llamador autorizado es el único dueño del bus.
class Rtc {
 public:
  explicit Rtc(RtcBus& bus) : bus_(bus) {}

  RtcSnapshot sample(uint32_t now_ms);
  RtcSnapshot adjust(uint64_t epoch_s, uint32_t now_ms);

 private:
  RtcSnapshot read_clock(uint32_t now_ms);

  RtcBus& bus_;
  bool adjustment_unverified_ = false;
};

}  // namespace token
