#include <Arduino.h>
#include <atomic>

#include "input.h"
#include "rtc_wire.h"
#include "state_machine.h"
#include "storage_nvs.h"

namespace {

struct PinReply {
  uint32_t generation;
  token::PinCheck result;
};

constexpr uint8_t INPUT_QUEUE_SIZE = 32;
token::WireRtcBus rtc_bus(Wire);
token::Rtc rtc(rtc_bus);
token::RtcSnapshot rtc_snapshot = {};
token::NvsBlobStore nvs;
token::Storage storage(nvs);
token::StateMachine security(storage);
token::Input controls;

QueueHandle_t input_queue;
QueueHandle_t pin_replies;
TaskHandle_t crypto_task;
portMUX_TYPE pin_lock = portMUX_INITIALIZER_UNLOCKED;
token::PinJob pin_mailbox = {};
bool pin_ready = false;
std::atomic<bool> io_fault{false};

bool ready = false;
bool rtc_ready = false;
uint32_t last_rtc_ms = 0;

void task_input(void*) {
  TickType_t last_tick = xTaskGetTickCount();
  for (;;) {
    token::InputEvent events[4];
    const uint8_t count = controls.poll(millis(), events);
    for (uint8_t i = 0; i < count; ++i) {
      if (xQueueSend(input_queue, &events[i], 0) != pdPASS) {
        io_fault.store(true);
      }
    }
    vTaskDelayUntil(&last_tick, 1);
  }
}

void task_pin(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    token::PinJob job;
    portENTER_CRITICAL(&pin_lock);
    const bool pending = pin_ready;
    if (pending) {
      job = pin_mailbox;
      token::wipe(&pin_mailbox, sizeof(pin_mailbox));
      pin_ready = false;
    }
    portEXIT_CRITICAL(&pin_lock);
    if (pending) {
      const PinReply reply{job.generation, token::check_pin(job)};
      token::wipe(&job, sizeof(job));
      if (xQueueSend(pin_replies, &reply, 0) != pdPASS) {
        io_fault.store(true);
      }
    }
  }
}

void queue_pin_job() {
  token::PinJob job;
  if (!security.take_pin_job(job)) return;

  portENTER_CRITICAL(&pin_lock);
  const bool available = !pin_ready;
  if (available) {
    pin_mailbox = job;
    pin_ready = true;
  }
  portEXIT_CRITICAL(&pin_lock);
  token::wipe(&job, sizeof(job));

  if (available) {
    xTaskNotifyGive(crypto_task);
  } else {
    security.fault(millis());
  }
}

void drop_stale_pin() {
  portENTER_CRITICAL(&pin_lock);
  if (pin_ready && pin_mailbox.generation != security.generation()) {
    token::wipe(&pin_mailbox, sizeof(pin_mailbox));
    pin_ready = false;
  }
  portEXIT_CRITICAL(&pin_lock);
}

void poll_rtc(uint32_t now_ms) {
  if (now_ms - last_rtc_ms < token::RTC_POLL_MS) return;

  last_rtc_ms = now_ms;
  if (!rtc_ready) {
    rtc_ready = rtc_bus.begin();
  }
  rtc_snapshot = rtc_ready ? rtc.sample(millis()) : token::RtcSnapshot{};
}

}  // namespace

void setup() {
  token::begin_rgb();
  const uint32_t now_ms = millis();
  controls.begin(now_ms);
  security.boot(now_ms, controls.confirm_held(), controls.cancel_held());
  last_rtc_ms = now_ms - token::RTC_POLL_MS;

  input_queue = xQueueCreate(INPUT_QUEUE_SIZE, sizeof(token::InputEvent));
  pin_replies = xQueueCreate(2, sizeof(PinReply));
  ready = input_queue && pin_replies
      && xTaskCreatePinnedToCore(task_pin, "PIN", 6144, nullptr, 1, &crypto_task, 0) == pdPASS
      && xTaskCreatePinnedToCore(task_input, "Input", 3072, nullptr, 2, nullptr, 1) == pdPASS;
  if (!ready) security.fault(millis());
}

void loop() {
  if (ready) {
    token::InputEvent event;
    for (uint8_t i = 0; i < INPUT_QUEUE_SIZE && !io_fault.load()
         && xQueueReceive(input_queue, &event, 0) == pdPASS; ++i) {
      security.input(event, millis());
    }

    if (io_fault.load()) {
      security.fault(millis());
      drop_stale_pin();
      ready = false;
    } else {
      security.tick(millis());
      drop_stale_pin();
      PinReply reply;
      while (xQueueReceive(pin_replies, &reply, 0) == pdPASS) {
        security.finish_pin(reply.generation, reply.result, millis());
      }
      queue_pin_job();
      poll_rtc(millis());
    }
  }
  token::show_rgb(security.rgb(millis(), rtc_snapshot.valid));
  delay(1);
}
