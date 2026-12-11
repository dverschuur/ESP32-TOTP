#pragma once

#include <ctime>

#include "Wire.h"

class RTC_DS3231 {
 public:
  bool begin(TwoWire* wire) { return wire->detected; }
};

// Calendario UTC de host con la API de DateTime.
class DateTime {
 public:
  explicit DateTime(uint32_t epoch_s) : epoch_s_(epoch_s) {
    static_assert(sizeof(std::time_t) >= 8, "El harness necesita fechas posteriores a 2038");
    const auto seconds = static_cast<std::time_t>(epoch_s);
    time_ = *std::gmtime(&seconds);
  }

  DateTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute,
           uint8_t second) {
    time_.tm_year = year - 1900;
    time_.tm_mon = month - 1;
    time_.tm_mday = day;
    time_.tm_hour = hour;
    time_.tm_min = minute;
    time_.tm_sec = second;
#ifdef _WIN32
    const auto seconds = _mkgmtime64(&time_);
#else
    const auto seconds = timegm(&time_);
#endif
    valid_ = seconds >= 0 && seconds <= UINT32_MAX && this->year() == year
        && this->month() == month && this->day() == day && this->hour() == hour
        && this->minute() == minute && this->second() == second;
    if (valid_) epoch_s_ = static_cast<uint32_t>(seconds);
  }

  bool isValid() const { return valid_; }
  uint32_t unixtime() const { return epoch_s_; }
  uint16_t year() const { return time_.tm_year + 1900; }
  uint8_t month() const { return time_.tm_mon + 1; }
  uint8_t day() const { return time_.tm_mday; }
  uint8_t hour() const { return time_.tm_hour; }
  uint8_t minute() const { return time_.tm_min; }
  uint8_t second() const { return time_.tm_sec; }
  uint8_t dayOfTheWeek() const { return time_.tm_wday; }

 private:
  std::tm time_ = {};
  uint32_t epoch_s_ = 0;
  bool valid_ = true;
};
