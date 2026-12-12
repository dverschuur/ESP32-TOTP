#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

class TwoWire {
 public:
  void begin() {}
  void setClock(uint32_t frequency) { assert(frequency == 100000); }
  void setWireTimeout(uint32_t duration, bool reset) {
    assert(reset);
    timeout_us = duration;
  }
  bool getWireTimeoutFlag() const { return timed_out; }
  void clearWireTimeoutFlag() { timed_out = false; }

  bool begin(int sda, int scl, uint32_t frequency) {
    assert(sda == 21 && scl == 22 && frequency == 100000);
    return begin_ok;
  }

  void setTimeOut(uint16_t duration) { timeout_ms = duration; }
  void beginTransmission(uint8_t address) { tx_address = address; }
  size_t write(uint8_t value) {
    selected_reg = value;
    return reg_size;
  }
  size_t write(const uint8_t*, size_t size) { return short_write ? size - 1 : size; }
  uint8_t endTransmission(bool stop = true) {
    sent_stop = stop;
    if (tx_address != 0x68) {
      ++probes;
      if (probe_timeout) {
        timed_out = true;
        return 5;
      }
      return tx_address == lcd_address ? 0 : 2;
    }
    return transmission_status;
  }
  size_t requestFrom(uint8_t address, size_t, bool stop) {
    assert(address == 0x68 && !sent_stop && stop);
    ++requests;
    return received;
  }
  int read() { return next_byte; }

  bool begin_ok = true;
  bool detected = true;
  bool sent_stop = true;
  bool short_write = false;
  uint16_t timeout_ms = 0;
  uint32_t timeout_us = 0;
  bool timed_out = false;
  uint8_t transmission_status = 0;
  uint8_t tx_address = 0;
  uint8_t lcd_address = 0;
  unsigned probes = 0;
  bool probe_timeout = false;
  uint8_t selected_reg = 0;
  size_t reg_size = 1;
  size_t received = 0;
  unsigned requests = 0;
  int next_byte = 0;
};
