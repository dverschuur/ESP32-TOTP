#pragma once

#include <RTClib.h>
#include <Wire.h>

#include "rtc.h"

namespace token {

class WireRtcBus final : public RtcBus {
 public:
  explicit WireRtcBus(TwoWire& wire) : wire_(wire) {}

  bool begin();
  bool read(uint8_t reg, uint8_t* data, size_t size) override;
  bool write(uint8_t reg, const uint8_t* data, size_t size) override;

 private:
  TwoWire& wire_;
  RTC_DS3231 rtc_;
};

}  // namespace token
