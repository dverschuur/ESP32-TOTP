#include <Arduino.h>

#include "config.h"
#include "display_protocol.h"
#include "lcd_driver.h"
#include "matrix_driver.h"

namespace {

constexpr auto MATRIX_TYPE = MD_MAX72XX::FC16_HW;
constexpr auto MATRIX_ROTATION = mega::Rotation::DEG_0;
constexpr uint8_t RX_BUDGET = 64;

mega::DisplayParser parser;
mega::DisplayLink link;
mega::LcdDriver lcd(mega::LCD_ADDRESS);
mega::MatrixDriver matrix(MATRIX_TYPE, MATRIX_ROTATION);

void receive_frames() {
  for (uint8_t i = 0; i < RX_BUDGET && Serial1.available(); ++i) {
    mega::View view;
    if (parser.push(static_cast<uint8_t>(Serial1.read()), view)) {
      link.accept(view, millis());
    }
  }
}

}  // namespace

void setup() {
  Serial1.begin(mega::DISPLAY_BAUD);
  pinMode(mega::MEGA_RX, INPUT);
  digitalWrite(mega::MEGA_RX, LOW);
  matrix.begin();
  lcd.begin();
  link.begin(millis());
}

void loop() {
  receive_frames();
  auto output = mega::render(link.current(millis()));
  matrix.show(output);

  if (!lcd.ready()) {
    if (!lcd.try_initialize()) return;
    // Consultar la UART y los plazos de nuevo tras inicializar el LCD.
    receive_frames();
    output = mega::render(link.current(millis()));
    matrix.show(output);
  }
  lcd.show(output);
}
