#include <cassert>
#include <cstring>
#include <string>
#include <vector>

#include "controller.h"

using namespace token;

namespace {

constexpr char ID[] = "0123456789abcdef";
constexpr char OTHER[] = "1111111111111111";
constexpr char NONCE[] = "00112233445566778899aabbccddeeff";
constexpr char KEY1[] = "3132333435363738393031323334353637383930";
constexpr char KEY2[] = "000102030405060708090a0b0c0d0e0f10111213";

class MemoryNvs final : public BlobStore {
 public:
  BlobStatus read(RecordBlob& output) override {
    std::memcpy(output, record, sizeof(record));
    return exists ? BlobStatus::FOUND : BlobStatus::MISSING;
  }
  bool write(const RecordBlob& input) override {
    if (fail) return false;
    std::memcpy(record, input, sizeof(record));
    exists = true;
    return true;
  }
  RecordBlob record = {};
  bool exists = false;
  bool fail = false;
};

class TestPort final : public ControllerPort {
 public:
  bool send_pc(const PcReply& reply) override {
    replies.push_back(reply);
    return true;
  }
  bool start_crypto(const CryptoWork& work) override {
    if (fail_work) return false;
    jobs.push_back(work);
    return true;
  }
  bool start_time(const TimeWork& work) override {
    adjustments.push_back(work);
    return true;
  }

  bool fail_work = false;
  std::vector<PcReply> replies;
  std::vector<CryptoWork> jobs;
  std::vector<TimeWork> adjustments;
};

Command parse(const std::string& text) {
  PcParser parser;
  Command command;
  unsigned count = 0;
  for (const uint8_t byte : text) {
    if (parser.push(byte, command)) ++count;
  }
  assert(count == 1);
  return command;
}

std::string string(const Frame& frame) {
  return std::string(frame.text, frame.size);
}

std::string provision_line() {
  return std::string("PROVISION,") + ID + "," + KEY1 + "," + KEY2 + ","
      + std::string(32, '0') + "," + std::string(64, '0') + "\n";
}

struct Fixture {
  MemoryNvs nvs;
  Storage storage{nvs};
  TestPort port;
  Controller controller{storage, port};

  void seed() {
    auto command = parse(provision_line());
    const char pin[PIN_LENGTH] = {'0', '0', '0', '0'};
    assert(derive_pin(pin, command.record.pin_salt, command.record.pin_verifier));
    assert(encode_record(command.record, nvs.record));
    nvs.exists = true;
  }

  void send(const std::string& text, uint32_t now_ms) {
    auto command = parse(text);
    command.received_ms = now_ms;
    controller.command(command, now_ms);
  }
  void press(InputKind kind, uint32_t now_ms) {
    controller.input({kind, now_ms}, now_ms);
  }
  std::string last() const { return string(port.replies.back().frame); }

  void open(uint32_t now_ms) {
    press(InputKind::ENCODER_PRESS, now_ms);
    for (uint8_t i = 0; i < PIN_LENGTH; ++i) {
      press(InputKind::ENCODER_RELEASE, now_ms);
      press(InputKind::ENCODER_PRESS, now_ms);
    }
    controller.poll(now_ms);
    const auto job = port.jobs.back();
    assert(job.kind == CryptoKind::PIN);
    controller.crypto_result(execute_crypto(job), now_ms);
  }

  void enter_config(uint32_t now_ms) {
    open(now_ms);
    press(InputKind::CONFIRM_PRESS, now_ms + 1);
    press(InputKind::CANCEL_PRESS, now_ms + 1);
    controller.poll(now_ms + 1 + CONFIG_HOLD_MS);
    assert(string(controller.display(now_ms + 1 + CONFIG_HOLD_MS)) == "STATE,CONFIG\n");
    press(InputKind::CONFIRM_RELEASE, now_ms + 2 + CONFIG_HOLD_MS);
    press(InputKind::CANCEL_RELEASE, now_ms + 2 + CONFIG_HOLD_MS);
  }
};

void parser() {
  assert(parse(std::string("HELLO,") + ID + "\r\n").kind == CommandKind::HELLO);
  assert(parse(std::string("STATUS,") + ID + "\n").kind == CommandKind::STATUS);
  assert(parse(std::string("TIME,") + ID + ",946684800\n").epoch_s == RTC_MIN_EPOCH_S);
  assert(parse(std::string("TIME,") + ID + ",4102444799\n").epoch_s == RTC_MAX_EPOCH_S);
  assert(parse(std::string("TIME,") + ID + ",4102444800\n").error == Reason::BAD_ARG);
  assert(parse(std::string("TIME,") + ID + ",+946684800\n").error == Reason::BAD_ARG);
  assert(parse(std::string("AUTH,") + ID + ",00\n").error == Reason::BAD_ARG);
  assert(parse(std::string("WIFI,") + ID + "\n").error == Reason::UNKNOWN_CMD);
  assert(parse(std::string("HELLO,") + ID + ",\n").error == Reason::BAD_FRAME);
  assert(parse(std::string("HELLO,") + "0123456789abcdeF\n").error == Reason::BAD_ARG);
  const auto embedded_cr = parse("HELLO,0123\r456789abcdef\n");
  assert(embedded_cr.error == Reason::BAD_FRAME && embedded_cr.id[1] == 0);
  const auto malformed = parse(std::string("AUTH,") + ID + "," + NONCE + "\rX\n");
  assert(malformed.error == Reason::BAD_FRAME && malformed.id[0] == 0x01);
  assert(parse("T 1700000000\n").error == Reason::BAD_FRAME);

  const auto line = provision_line();
  assert(line.size() == 207);
  assert(parse(line).kind == CommandKind::PROVISION);
  auto same_keys = line;
  same_keys.replace(same_keys.find(KEY2), 40, KEY1);
  assert(parse(same_keys).error == Reason::BAD_ARG);
  auto with_nul = line;
  with_nul[35] = '\0';
  assert(parse(with_nul).error == Reason::BAD_FRAME);

  PcParser stream;
  Command command;
  for (const uint8_t byte : std::string("AUTH,") + ID + "," + std::string(450, '0')) {
    assert(!stream.push(byte, command));
  }
  assert(stream.push('\n', command) && command.error == Reason::BAD_FRAME);
  assert(command.id[0] == 0x01);
  for (const uint8_t byte : std::string("HELLO,") + ID) assert(!stream.push(byte, command));
  assert(stream.push('\n', command) && command.kind == CommandKind::HELLO);
  stream.invalidate();
  for (const uint8_t byte : std::string("HELLO,") + ID) assert(!stream.push(byte, command));
  assert(stream.push('\n', command) && command.error == Reason::BAD_FRAME);
}

void auth() {
  Fixture fixture;
  fixture.seed();
  fixture.controller.boot(0, false, false);
  const auto message = std::string("AUTH,") + ID + "," + NONCE + "\n";
  fixture.send(std::string("HELLO,") + ID + "\n", 1);
  assert(fixture.last() == std::string("HELLO,") + ID + ",1\n");
  fixture.send(message, 2);
  assert(fixture.last() == std::string("ERR,") + ID + ",LOCKED\n");
  fixture.open(3);
  fixture.press(InputKind::CONFIRM_PRESS, 4);
  fixture.send(message, 5);
  assert(fixture.last() == std::string("PENDING,") + ID + "\n");
  assert(string(fixture.controller.display(5)) == "STATE,CONFIRM\n");
  const size_t old_count = fixture.port.jobs.size();
  fixture.send(message, 6);
  assert(fixture.last() == std::string("ERR,") + ID + ",BUSY\n");
  fixture.send(std::string("AUTH,") + OTHER + "," + NONCE + "\n", 7);
  assert(fixture.last() == std::string("ERR,") + OTHER + ",BUSY\n");
  fixture.controller.poll(8);
  assert(fixture.port.jobs.size() == old_count);
  fixture.press(InputKind::CONFIRM_RELEASE, 9);
  fixture.press(InputKind::CONFIRM_PRESS, 10);
  fixture.controller.poll(10);
  assert(fixture.port.jobs.back().kind == CryptoKind::AUTH);
  auto mac = execute_crypto(fixture.port.jobs.back());
  auto wrong_id = mac;
  wrong_id.id[0] ^= 1;
  fixture.controller.crypto_result(wrong_id, 11);
  assert(fixture.last() == std::string("ERR,") + OTHER + ",BUSY\n");
  fixture.controller.crypto_result(mac, 12);
  assert(fixture.last() == std::string("MAC,") + ID + ",f4764a203e46109d8cda8d7b4bcf604b0919c66e\n");
  const auto reply = fixture.port.replies.back();
  assert(string(pc_frame_for_send(reply, fixture.controller.generation(), 12)) == fixture.last());
  const size_t replies = fixture.port.replies.size();
  fixture.controller.crypto_result(mac, 13);
  assert(fixture.port.replies.size() == replies);
  fixture.press(InputKind::CANCEL_PRESS, 14);
  assert(string(pc_frame_for_send(reply, fixture.controller.generation(), 14))
         == std::string("ERR,") + ID + ",CANCELLED\n");
  assert(string(pc_frame_for_send(reply, fixture.controller.generation(), CONFIRM_TIMEOUT_MS + 5))
         == std::string("ERR,") + ID + ",TIMEOUT\n");
}

void stale_auth() {
  Fixture fixture;
  fixture.seed();
  fixture.controller.boot(0, false, false);
  fixture.open(1);
  const auto message = std::string("AUTH,") + ID + "," + NONCE + "\n";
  fixture.send(message, 2);
  fixture.press(InputKind::CONFIRM_PRESS, 3);
  fixture.controller.poll(3);
  const auto reply = execute_crypto(fixture.port.jobs.back());
  fixture.controller.crypto_result(reply, CONFIRM_TIMEOUT_MS + 2);
  assert(fixture.last() == std::string("ERR,") + ID + ",TIMEOUT\n");
  const auto replies = fixture.port.replies.size();
  fixture.controller.crypto_result(reply, CONFIRM_TIMEOUT_MS + 3);
  assert(fixture.port.replies.size() == replies);

  fixture.press(InputKind::CONFIRM_RELEASE, CONFIRM_TIMEOUT_MS + 4);
  fixture.send(message, CONFIRM_TIMEOUT_MS + 5);
  fixture.press(InputKind::CANCEL_PRESS, CONFIRM_TIMEOUT_MS + 6);
  assert(fixture.last() == std::string("ERR,") + ID + ",CANCELLED\n");
  assert(string(fixture.controller.display(CONFIRM_TIMEOUT_MS + 6)) == "STATE,LOCKED\n");
}

void configuration() {
  Fixture blank;
  blank.controller.boot(0, true, true);
  const auto provision = provision_line();
  blank.send(provision, 1);
  assert(blank.last() == std::string("ERR,") + ID + ",NOT_CONFIG\n");
  blank.controller.poll(3000);
  blank.send(std::string("TIME,") + ID + ",1700000000\n", 3001);
  assert(blank.last() == std::string("ERR,") + ID + ",NOT_CONFIG\n");
  blank.send(provision, 3002);
  assert(blank.last() == std::string("PENDING,") + ID + "\n");
  blank.press(InputKind::CONFIRM_PRESS, 3003);
  blank.controller.poll(3003);
  assert(!blank.nvs.exists);
  blank.press(InputKind::CONFIRM_RELEASE, 3004);
  blank.press(InputKind::CANCEL_RELEASE, 3004);
  blank.press(InputKind::CONFIRM_PRESS, 3005);
  blank.controller.poll(3005);
  assert(blank.nvs.exists && blank.last() == std::string("OK,") + ID + ",PROVISION\n");
  assert(string(blank.controller.display(3006)) == "STATE,LOCKED\n");
  blank.send(provision, 3006);
  assert(blank.last() == std::string("ERR,") + ID + ",ALREADY_PROVISIONED\n");

  Fixture fixture;
  fixture.seed();
  fixture.controller.boot(0, false, false);
  fixture.enter_config(10);
  constexpr uint32_t NOW = 3100;
  const auto time = std::string("TIME,") + ID + ",1700000000\n";
  fixture.send(time, NOW);
  fixture.controller.poll(NOW + 2000);
  assert(fixture.port.adjustments.empty());
  fixture.press(InputKind::CONFIRM_PRESS, NOW + 2001);
  fixture.controller.poll(NOW + 2001);
  assert(fixture.port.adjustments.back().epoch_at(NOW + 2001) == 1700000002);
  assert(fixture.port.adjustments.back().epoch_at(NOW + 3000) == 1700000003);
  const auto first = fixture.port.adjustments.back();
  fixture.controller.time_result({{0, false, NOW + 2002}, first.generation}, NOW + 2002);
  assert(fixture.last() == std::string("ERR,") + ID + ",RTC\n");
  fixture.press(InputKind::CONFIRM_RELEASE, NOW + 2003);
  fixture.send(time, NOW + 2004);
  fixture.press(InputKind::CONFIRM_PRESS, NOW + 2005);
  fixture.controller.poll(NOW + 2005);
  const auto second = fixture.port.adjustments.back();
  fixture.controller.time_result({{second.epoch_s, true, NOW + 2006}, first.generation}, NOW + 2006);
  assert(fixture.last() == std::string("PENDING,") + ID + "\n");
  fixture.controller.time_result({{second.epoch_s, true, NOW + 2006}, second.generation}, NOW + 2006);
  assert(fixture.last() == std::string("OK,") + ID + ",TIME\n");

  Fixture unavailable;
  unavailable.controller.boot(0, true, true);
  unavailable.controller.poll(3000);
  unavailable.press(InputKind::CONFIRM_RELEASE, 3001);
  unavailable.press(InputKind::CANCEL_RELEASE, 3001);
  unavailable.send(provision, 3002);
  unavailable.nvs.fail = true;
  unavailable.press(InputKind::CONFIRM_PRESS, 3003);
  unavailable.controller.poll(3003);
  assert(unavailable.last() == std::string("ERR,") + ID + ",STORAGE\n");
  assert(!unavailable.nvs.exists);
}

void display() {
  Fixture fixture;
  fixture.seed();
  fixture.controller.boot(0, false, false);
  fixture.open(1);
  fixture.controller.update_rtc({1111111109, true, 10});
  fixture.controller.poll(10);
  assert(fixture.port.jobs.back().kind == CryptoKind::TOTP);
  const auto result = execute_crypto(fixture.port.jobs.back());
  fixture.controller.crypto_result(result, 11);
  assert(string(fixture.controller.display(11)) == "TOTP,081804,1\n");
  fixture.controller.update_rtc({1111111110, true, 12});
  assert(string(fixture.controller.display(12)) == "STATE,PROCESSING\n");
  fixture.controller.poll(12);
  fixture.controller.crypto_result(result, 13);
  assert(string(fixture.controller.display(13)) == "STATE,PROCESSING\n");
  fixture.controller.crypto_result(execute_crypto(fixture.port.jobs.back()), 14);
  assert(string(fixture.controller.display(14)) == "TOTP,050471,30\n");
  assert(string(fixture.controller.display(612)) == "ERR,RTC\n");
  fixture.press(InputKind::CANCEL_PRESS, 613);
  assert(string(fixture.controller.display(613)) == "STATE,LOCKED\n");

  DisplayHeartbeat heartbeat;
  const auto locked = display_state("LOCKED");
  const auto blocked = display_block(30);
  assert(heartbeat.due(locked, UINT32_MAX - 100));
  heartbeat.sent(locked, UINT32_MAX - 100);
  assert(!heartbeat.due(locked, 898));
  assert(heartbeat.due(locked, 899));
  assert(heartbeat.due(blocked, 1));
}

void saturated() {
  Fixture fixture;
  fixture.seed();
  fixture.controller.boot(0, false, false);
  fixture.open(1);
  fixture.port.fail_work = true;
  fixture.send(std::string("AUTH,") + ID + "," + NONCE + "\n", 2);
  fixture.press(InputKind::CONFIRM_PRESS, 3);
  fixture.controller.poll(3);
  assert(fixture.last() == std::string("ERR,") + ID + ",INTERNAL\n");
  assert(string(fixture.controller.display(3)) == "ERR,INTERNAL\n");

  Fixture blocked;
  auto seed = parse(provision_line()).record;
  seed.penalty_level = 1;
  seed.lockout_seconds = 30;
  assert(encode_record(seed, blocked.nvs.record));
  blocked.nvs.exists = true;
  blocked.controller.boot(0, false, false);
  blocked.send(std::string("AUTH,") + ID + "," + NONCE + "\n", 1);
  assert(blocked.last() == std::string("ERR,") + ID + ",BLOCKED\n");
  assert(string(blocked.controller.display(30000)) == "BLOCK,1\n");
  blocked.controller.poll(30000);
  assert(string(blocked.controller.display(30000)) == "STATE,LOCKED\n");
}

}  // namespace

int main(int argc, char** argv) {
  assert(argc == 2);
  if (std::strcmp(argv[1], "parser") == 0) parser();
  else if (std::strcmp(argv[1], "auth") == 0) auth();
  else if (std::strcmp(argv[1], "late") == 0) stale_auth();
  else if (std::strcmp(argv[1], "config") == 0) configuration();
  else if (std::strcmp(argv[1], "display") == 0) display();
  else if (std::strcmp(argv[1], "saturated") == 0) saturated();
  else return 1;
}
