#include <Arduino.h>
#include <atomic>
#include <string.h>

#include "controller.h"
#include "input.h"
#include "rtc_wire.h"
#include "storage_nvs.h"
#include "tasks.h"

namespace token {
namespace {

constexpr uint8_t INPUT_DEPTH = 32;
constexpr uint8_t COMMAND_DEPTH = 8;
constexpr uint8_t WORK_DEPTH = 4;
constexpr uint8_t OUTPUT_DEPTH = 12;
constexpr uint8_t UART_READ_BUDGET = 96;

// Cola corta para tramas de aprovisionamiento y jobs con PIN o claves.
// FreeRTOS conserva la última copia en cada slot de sus colas normales.
template<typename T, uint8_t N>
class WipingQueue {
 public:
  bool push(const T& item) {
    portENTER_CRITICAL(&lock_);
    const bool available = count_ < N;
    if (available) {
      slots_[(head_ + count_) % N] = item;
      ++count_;
    }
    portEXIT_CRITICAL(&lock_);
    return available;
  }

  bool pop(T& item) {
    portENTER_CRITICAL(&lock_);
    const bool available = count_ != 0;
    if (available) {
      item = slots_[head_];
      wipe(&slots_[head_], sizeof(T));
      head_ = (head_ + 1) % N;
      --count_;
    }
    portEXIT_CRITICAL(&lock_);
    return available;
  }

 private:
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
  T slots_[N] = {};
  uint8_t head_ = 0;
  uint8_t count_ = 0;
};

QueueHandle_t inputs, results, rtc_samples, rtc_requests, rtc_results;
WipingQueue<Command, COMMAND_DEPTH> commands;
WipingQueue<CryptoWork, WORK_DEPTH> work_queue;
WipingQueue<PcReply, OUTPUT_DEPTH> pc_output;
SemaphoreHandle_t tx_gate;
TaskHandle_t crypto_handle;

std::atomic<bool> failed{false};
std::atomic<bool> uart_rx_error{false};
std::atomic<uint32_t> live_generation{0};
std::atomic<bool> started{false};
Frame display_snapshot = {};
uint32_t display_updated_ms = 0;
bool confirm_at_boot = false;
bool cancel_at_boot = false;

WireRtcBus rtc_bus(Wire);
Rtc rtc(rtc_bus);
NvsBlobStore nvs;
Storage storage(nvs);
Input controls;

class TaskPort final : public ControllerPort {
 public:
  bool send_pc(const PcReply& reply) override { return pc_output.push(reply); }

  bool start_crypto(const CryptoWork& work) override {
    if (!work_queue.push(work)) return false;
    xTaskNotifyGive(crypto_handle);
    return true;
  }

  bool start_time(const TimeWork& work) override {
    live_generation.store(work.generation);
    return xQueueSend(rtc_requests, &work, 0) == pdPASS;
  }
};

TaskPort port;
Controller controller(storage, port);

#ifdef TOKEN_DIAGNOSTIC_CORES
std::atomic<unsigned> cores[2] = {};
void mark_core(unsigned bit) { cores[xPortGetCoreID()].fetch_or(bit); }
#else
void mark_core(unsigned) {}
#endif

void wait_for_start() {
  while (!started.load()) vTaskDelay(1);
}

void task_input(void*) {
  wait_for_start();
  mark_core(1);
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    InputEvent events[4];
    const uint8_t count = controls.poll(millis(), events);
    for (uint8_t i = 0; i < count; ++i) {
      if (xQueueSend(inputs, &events[i], 0) != pdPASS) failed.store(true);
    }
    vTaskDelayUntil(&last, 1);
  }
}

void task_crypto(void*) {
  wait_for_start();
  mark_core(2);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(RTC_POLL_MS));
    CryptoWork work;
    while (work_queue.pop(work)) {
      CryptoReply result = execute_crypto(work);
      wipe(&work, sizeof(work));
      if (xQueueSend(results, &result, 0) != pdPASS) failed.store(true);
      wipe(&result, sizeof(result));
    }
  }
}

void task_rtc(void*) {
  wait_for_start();
  mark_core(4);
  bool ready = false;
  uint32_t last_sample_ms = millis() - RTC_POLL_MS;
  for (;;) {
    const uint32_t now_ms = millis();
    if (now_ms - last_sample_ms >= RTC_POLL_MS) {
      if (!ready) ready = rtc_bus.begin();
      const auto sample_ms = millis();
      const auto snapshot = ready ? rtc.sample(sample_ms) : RtcSnapshot{0, false, sample_ms};
      xQueueOverwrite(rtc_samples, &snapshot);
      last_sample_ms = sample_ms;
    }
    const uint32_t elapsed_ms = millis() - last_sample_ms;
    const auto remaining_ms = elapsed_ms < RTC_POLL_MS ? RTC_POLL_MS - elapsed_ms : 0;
    TimeWork work;
    if (xQueueReceive(rtc_requests, &work, pdMS_TO_TICKS(remaining_ms)) == pdPASS) {
      const uint32_t started_ms = millis();
      if (work.generation != live_generation.load()
          || started_ms - work.started_ms >= CONFIRM_TIMEOUT_MS) continue;
      const auto sample = ready ? rtc.adjust(work.epoch_at(started_ms), started_ms)
                                : RtcSnapshot{0, false, started_ms};
      xQueueOverwrite(rtc_samples, &sample);
      const TimeReply reply{sample, work.generation};
      if (xQueueSend(rtc_results, &reply, 0) != pdPASS) failed.store(true);
    }
  }
}

void task_state(void*) {
  wait_for_start();
  mark_core(8);
  controller.boot(millis(), confirm_at_boot, cancel_at_boot);
  for (;;) {
    // Esta exclusión ordena un cambio de autorización con la entrega del frame a UART.
    xSemaphoreTake(tx_gate, portMAX_DELAY);
    RtcSnapshot snapshot;
    if (xQueueReceive(rtc_samples, &snapshot, 0) == pdPASS) controller.update_rtc(snapshot);
    if (failed.exchange(false)) controller.fault(millis());

    InputEvent event;
    for (uint8_t i = 0; i < INPUT_DEPTH && xQueueReceive(inputs, &event, 0) == pdPASS; ++i) {
      controller.input(event, millis());
    }
    live_generation.store(controller.generation());

    CryptoReply result;
    for (uint8_t i = 0; i < WORK_DEPTH && xQueueReceive(results, &result, 0) == pdPASS; ++i) {
      controller.crypto_result(result, millis());
      wipe(&result, sizeof(result));
    }
    TimeReply adjustment;
    if (xQueueReceive(rtc_results, &adjustment, 0) == pdPASS) {
      controller.time_result(adjustment, millis());
    }
    Command command;
    if (commands.pop(command)) {
      controller.command(command, millis());
      wipe(&command, sizeof(command));
    }
    if (failed.exchange(false)) controller.fault(millis());
    controller.poll(millis());
    const uint32_t now_ms = millis();
    live_generation.store(controller.generation());
    display_snapshot = controller.display(now_ms);
    display_updated_ms = now_ms;
    show_rgb(controller.rgb(now_ms));
    xSemaphoreGive(tx_gate);
    vTaskDelay(1);
  }
}

void read_pc(PcParser& parser) {
  for (uint8_t i = 0; i < UART_READ_BUDGET && Serial.available(); ++i) {
    if (uart_rx_error.exchange(false)) parser.invalidate();
    Command command;
    if (!parser.push(static_cast<uint8_t>(Serial.read()), command)) continue;
    command.received_ms = millis();
    if (!commands.push(command)) {
      PcReply reply = {};
      reply.frame = error_frame(command.id, Reason::INTERNAL);
      pc_output.push(reply);
      failed.store(true);
    }
    wipe(&command, sizeof(command));
  }
}

void task_uart(void*) {
  wait_for_start();
  mark_core(16);
  Serial.setRxBufferSize(512);
  Serial.setTxBufferSize(256);
  Serial2.setTxBufferSize(128);
  Serial.begin(PC_BAUD, SERIAL_8N1);
  Serial.onReceiveError([](hardwareSerial_error_t) {
    uart_rx_error.store(true);
    failed.store(true);
  });
  Serial2.begin(DISPLAY_BAUD, SERIAL_8N1, DISPLAY_UNUSED_RX, DISPLAY_TX);

  PcParser parser;
  PcReply pc_reply = {};
  bool has_reply = false;
  DisplayHeartbeat heartbeat;
#ifdef TOKEN_DIAGNOSTIC_CORES
  // Build de diagnóstico separado. El firmware normal solo emite protocolo v1.
  while ((cores[0].load() | cores[1].load()) != 31) vTaskDelay(1);
  Serial.printf("# CORE0 mask=%u CORE1 mask=%u\n", cores[0].load(), cores[1].load());
#endif
  for (;;) {
    read_pc(parser);
    if (xSemaphoreTake(tx_gate, 0) == pdPASS) {
      const uint32_t now_ms = millis();
      const bool state_fault = failed.load();
      if (!has_reply) has_reply = pc_output.pop(pc_reply);
      if (has_reply) {
        Frame frame = state_fault && pc_reply.guarded_mac ? error_frame(pc_reply.id, Reason::INTERNAL)
            : pc_frame_for_send(pc_reply, live_generation.load(), now_ms);
        if (Serial.availableForWrite() >= frame.size) {
          Serial.write(reinterpret_cast<const uint8_t*>(frame.text), frame.size);
          wipe(&pc_reply, sizeof(pc_reply));
          has_reply = false;
        }
        wipe(&frame, sizeof(frame));
      }
      const uint32_t display_age_ms = now_ms - display_updated_ms;
      Frame latest = display_snapshot;
      if (state_fault || display_age_ms >= 2 * DISPLAY_HEARTBEAT_MS) {
        latest = display_error(Reason::INTERNAL);
      } else if (display_age_ms >= RTC_POLL_MS && strncmp(latest.text, "TOTP,", 5) == 0) {
        latest = display_error(Reason::RTC);
      }
      if (heartbeat.due(latest, now_ms) && Serial2.availableForWrite() >= latest.size) {
        Serial2.write(reinterpret_cast<const uint8_t*>(latest.text), latest.size);
        heartbeat.sent(latest, now_ms);
      }
      xSemaphoreGive(tx_gate);
    }
    vTaskDelay(1);
  }
}

}  // namespace

bool start_tasks() {
  begin_rgb();
  controls.begin(millis());
  confirm_at_boot = controls.confirm_held();
  cancel_at_boot = controls.cancel_held();
  inputs = xQueueCreate(INPUT_DEPTH, sizeof(InputEvent));
  results = xQueueCreate(WORK_DEPTH, sizeof(CryptoReply));
  rtc_samples = xQueueCreate(1, sizeof(RtcSnapshot));
  rtc_requests = xQueueCreate(1, sizeof(TimeWork));
  rtc_results = xQueueCreate(1, sizeof(TimeReply));
  tx_gate = xSemaphoreCreateMutex();

  if (!inputs || !results || !rtc_samples || !rtc_requests || !rtc_results || !tx_gate
      || xTaskCreatePinnedToCore(task_crypto, "TaskCrypto", 6144, nullptr, 1, &crypto_handle, 0) != pdPASS
      || xTaskCreatePinnedToCore(task_rtc, "TaskRTC", 4096, nullptr, 2, nullptr, 0) != pdPASS
      || xTaskCreatePinnedToCore(task_input, "TaskInput", 3072, nullptr, 3, nullptr, 1) != pdPASS
      || xTaskCreatePinnedToCore(task_state, "TaskState", 6144, nullptr, 2, nullptr, 1) != pdPASS
      || xTaskCreatePinnedToCore(task_uart, "TaskUART", 4096, nullptr, 2, nullptr, 1) != pdPASS) {
    return false;
  }
  started.store(true);
  return true;
}

}  // namespace token
