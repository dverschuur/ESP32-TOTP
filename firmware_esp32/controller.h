#pragma once

#include "protocol.h"
#include "state_machine.h"

namespace token {

enum class CryptoKind { PIN, AUTH, TOTP };

struct CryptoWork {
  CryptoKind kind;
  uint32_t generation;
  RequestId id;
  Nonce nonce;
  Key key;
  PinJob pin;
  RtcSnapshot rtc;
};

struct CryptoReply {
  CryptoKind kind;
  uint32_t generation;
  RequestId id;
  Sha1Mac mac;
  TotpCode totp;
  uint64_t step;
  PinCheck pin;
  bool ok;
};

struct TimeWork {
  uint64_t epoch_s;
  uint32_t generation;
  uint32_t started_ms;
  uint32_t received_ms;

  uint64_t epoch_at(uint32_t now_ms) const {
    return epoch_s + (now_ms - received_ms) / 1000;
  }
};

struct TimeReply {
  RtcSnapshot sample;
  uint32_t generation;
};

struct PcReply {
  Frame frame;
  RequestId id;
  bool guarded_mac;
  uint32_t generation;
  uint32_t started_ms;
};

// Se evalúa al entregar el frame al periférico UART.
Frame pc_frame_for_send(const PcReply& reply, uint32_t generation, uint32_t now_ms);
CryptoReply execute_crypto(const CryptoWork& work);

class ControllerPort {
 public:
  virtual ~ControllerPort() = default;
  virtual bool send_pc(const PcReply& reply) = 0;
  virtual bool start_crypto(const CryptoWork& work) = 0;
  virtual bool start_time(const TimeWork& work) = 0;
};

class Controller {
 public:
  Controller(Storage& storage, ControllerPort& port) : storage_(storage), state_(storage), port_(port) {}

  void boot(uint32_t now_ms, bool confirm_held, bool cancel_held);
  void command(const Command& command, uint32_t now_ms);
  void input(const InputEvent& event, uint32_t now_ms);
  void poll(uint32_t now_ms);
  void fault(uint32_t now_ms);
  void update_rtc(RtcSnapshot snapshot);
  void crypto_result(const CryptoReply& reply, uint32_t now_ms);
  void time_result(const TimeReply& reply, uint32_t now_ms);
  Frame display(uint32_t now_ms) const;
  Rgb rgb(uint32_t now_ms) const;
  uint32_t generation() const { return state_.generation(); }

 private:
  void reconcile(uint32_t now_ms);
  bool send(const Frame& frame, uint32_t now_ms);
  void reject(Reason reason, uint32_t now_ms);
  void clear_pending();
  void dispatch(uint32_t now_ms);
  void schedule_totp();
  bool rtc_valid(uint32_t now_ms) const;

  Storage& storage_;
  StateMachine state_;
  ControllerPort& port_;
  Command pending_ = {};
  uint32_t requested_ms_ = 0;
  uint32_t request_generation_ = 0;
  bool dispatched_ = false;
  RtcSnapshot rtc_ = {};
  TotpCode cached_ = {};
  uint64_t queued_step_ = 0;
  uint32_t queued_generation_ = 0;
  uint32_t cached_generation_ = 0;
  bool totp_queued_ = false;
  bool totp_cached_ = false;
  bool success_ = false;
  uint32_t success_generation_ = 0;
  uint32_t success_ms_ = 0;
};

}  // namespace token
