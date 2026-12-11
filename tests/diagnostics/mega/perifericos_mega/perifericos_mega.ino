// Sonda de compilación de la fase 0 para ATmega2560.
#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <SPI.h>
#include <MD_MAX72xx.h>

constexpr uint8_t MATRIX_CS = 53;
hd44780_I2Cexp lcd;
// Este constructor usa MOSI y SCK del SPI físico del Mega.
MD_MAX72XX matrix(MD_MAX72XX::FC16_HW, MATRIX_CS, 1);

void setup() {
  Wire.begin();
  Wire.setClock(100000);
  Wire.setWireTimeout(25000, true);
  if (lcd.begin(16, 2) == 0) {
    lcd.print("Fase 0");
  }
  matrix.begin();
  matrix.control(MD_MAX72XX::INTENSITY, 0);
  matrix.clear();
}

void loop() {}
