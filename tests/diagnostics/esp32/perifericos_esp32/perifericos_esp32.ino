// Sonda de compilación de la fase 0 para el ESP32-WROOM-DA.
#include <Wire.h>
#include <RTClib.h>
#include <RotaryEncoder.h>
#include <Bounce2.h>

constexpr uint8_t BUTTON_PINS[] = {32, 13, 14};
RTC_DS3231 rtc;
RotaryEncoder encoder(25, 26, RotaryEncoder::LatchMode::FOUR3);
Bounce2::Button buttons[3];

void setup() {
  // RX2 interno sin cable en GPIO34. GPIO16 queda disponible para el RGB.
  Serial2.begin(9600, SERIAL_8N1, 34, 17);
  pinMode(16, OUTPUT);
  pinMode(19, OUTPUT);
  pinMode(23, OUTPUT);
  Wire.begin(21, 22, 100000);
  Wire.setTimeOut(100);
  rtc.begin(&Wire);
  for (uint8_t i = 0; i < 3; ++i) {
    buttons[i].attach(BUTTON_PINS[i], INPUT_PULLUP);
    buttons[i].interval(5);
    buttons[i].setPressedState(LOW);
  }
}

void loop() {
  encoder.tick();
  for (auto &button : buttons) {
    button.update();
  }
}
