#include "rtc.h"

namespace token {
namespace {

constexpr uint8_t TIME_REG = 0x00;
constexpr uint8_t STATUS_REG = 0x0F;
constexpr uint8_t OSF = 0x80;
constexpr uint8_t TIME_REGISTER_COUNT = 7;
constexpr uint8_t ADJUST_TOLERANCE_S = 2;

bool decode_bcd(uint8_t value, uint8_t min, uint8_t max, uint8_t& result) {
  const uint8_t units = value & 0x0F;
  const uint8_t tens = value >> 4;
  result = tens * 10 + units;
  return units <= 9 && tens <= 9 && result >= min && result <= max;
}

uint8_t encode_bcd(uint8_t value) {
  return ((value / 10) << 4) | (value % 10);
}

bool decode_hour(uint8_t reg, uint8_t& hour) {
  if (reg & 0x80) {
    return false;
  }
  if (!(reg & 0x40)) {
    return decode_bcd(reg, 0, 23, hour);
  }
  uint8_t hour_12;
  if (!decode_bcd(reg & 0x1F, 1, 12, hour_12)) {
    return false;
  }
  hour = (hour_12 % 12) + ((reg & 0x20) ? 12 : 0);
  return true;
}

bool decode_time(const uint8_t* data, uint64_t& epoch_s) {
  rtc_calendar::Fields fields = {};
  uint8_t year;
  if (!decode_bcd(data[0], 0, 59, fields.second)
      || !decode_bcd(data[1], 0, 59, fields.minute)
      || !decode_hour(data[2], fields.hour)
      || data[3] < 1 || data[3] > 7
      || !decode_bcd(data[4], 1, 31, fields.day)
      || !decode_bcd(data[5], 1, 12, fields.month)
      || !decode_bcd(data[6], 0, 99, year)) {
    return false;
  }
  fields.year = 2000 + year;
  return rtc_calendar::to_epoch(fields, epoch_s);
}

}  // namespace

RtcSnapshot Rtc::sample(uint32_t now_ms) {
  if (adjustment_unverified_) {
    return {0, false, now_ms};
  }
  return read_clock(now_ms);
}

RtcSnapshot Rtc::read_clock(uint32_t now_ms) {
  uint8_t data[TIME_REGISTER_COUNT];
  uint8_t status;
  uint64_t epoch_s;
  if (!bus_.read(TIME_REG, data, sizeof(data))
      || !bus_.read(STATUS_REG, &status, 1) || (status & OSF) != 0
      || !decode_time(data, epoch_s)) {
    return {0, false, now_ms};
  }
  return {epoch_s, true, now_ms};
}

RtcSnapshot Rtc::adjust(uint64_t epoch_s, uint32_t now_ms) {
  if (epoch_s < RTC_MIN_EPOCH_S || epoch_s > RTC_MAX_EPOCH_S) {
    return {0, false, now_ms};
  }
  const auto fields = rtc_calendar::from_epoch(epoch_s);
  const uint8_t data[] = {
      encode_bcd(fields.second), encode_bcd(fields.minute), encode_bcd(fields.hour),
      static_cast<uint8_t>(fields.weekday + 1), encode_bcd(fields.day),
      encode_bcd(fields.month), encode_bcd(fields.year - 2000),
  };
  // Una transacción fallida puede haber escrito parte de los registros.
  adjustment_unverified_ = true;
  uint8_t status;
  if (!bus_.write(TIME_REG, data, sizeof(data)) || !bus_.read(STATUS_REG, &status, 1)) {
    return {0, false, now_ms};
  }
  if (status & OSF) {
    status &= static_cast<uint8_t>(~OSF);
    if (!bus_.write(STATUS_REG, &status, 1)) {
      return {0, false, now_ms};
    }
  }
  const RtcSnapshot verified = read_clock(now_ms);
  if (!verified.valid || verified.epoch_s < epoch_s
      || verified.epoch_s - epoch_s > ADJUST_TOLERANCE_S) {
    return {0, false, now_ms};
  }
  adjustment_unverified_ = false;
  return verified;
}

}  // namespace token
