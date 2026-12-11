#include "rtc_wire.h"

namespace token {
namespace {

constexpr uint8_t RTC_ADDRESS = 0x68;

}  // namespace

bool WireRtcBus::begin() {
  if (!wire_.begin(RTC_SDA, RTC_SCL, RTC_BUS_HZ)) {
    return false;
  }
  wire_.setTimeOut(RTC_BUS_TIMEOUT_MS);
  return rtc_.begin(&wire_);
}

bool WireRtcBus::read(uint8_t reg, uint8_t* data, size_t size) {
  wire_.beginTransmission(RTC_ADDRESS);
  const size_t queued = wire_.write(reg);
  // En ESP32 se ejecuta la operación combinada al llamar requestFrom.
  const uint8_t status = wire_.endTransmission(queued != 1);
  if (status != 0 || queued != 1) {
    return false;
  }
  const size_t received = wire_.requestFrom(RTC_ADDRESS, size, true);
  if (received != size) {
    return false;
  }
  for (size_t i = 0; i < size; ++i) {
    const int value = wire_.read();
    if (value < 0) {
      return false;
    }
    data[i] = static_cast<uint8_t>(value);
  }
  return true;
}

bool WireRtcBus::write(uint8_t reg, const uint8_t* data, size_t size) {
  wire_.beginTransmission(RTC_ADDRESS);
  const size_t reg_size = wire_.write(reg);
  const size_t data_size = wire_.write(data, size);
  const uint8_t status = wire_.endTransmission();
  return status == 0 && reg_size == 1 && data_size == size;
}

namespace rtc_calendar {

bool to_epoch(const Fields& fields, uint64_t& epoch_s) {
  const DateTime date(fields.year, fields.month, fields.day, fields.hour,
                      fields.minute, fields.second);
  if (!date.isValid()) {
    return false;
  }
  epoch_s = date.unixtime();
  return epoch_s >= RTC_MIN_EPOCH_S && epoch_s <= RTC_MAX_EPOCH_S;
}

Fields from_epoch(uint64_t epoch_s) {
  static_assert(RTC_MAX_EPOCH_S <= UINT32_MAX, "DateTime admite todo el rango RTC v1");
  const DateTime date(static_cast<uint32_t>(epoch_s));
  return {date.year(), date.month(), date.day(), date.hour(), date.minute(),
          date.second(), date.dayOfTheWeek()};
}

}  // namespace rtc_calendar
}  // namespace token
