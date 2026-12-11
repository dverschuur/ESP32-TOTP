#include <Arduino.h>
#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>
#include <stdlib.h>
#include <string.h>

namespace {

constexpr uint8_t LCD_ADDRESS = 0;  // Cero activa la detección del backpack.
constexpr uint8_t LCD_COLUMNS = 16;
constexpr uint8_t LCD_ROWS = 2;
constexpr uint8_t MEGA_RX = 19;
constexpr uint32_t LCD_RETRY_MS = 1000;
constexpr uint32_t LINK_TIMEOUT_MS = 3000;
constexpr uint32_t I2C_TIMEOUT_US = 25000;

hd44780_I2Cexp lcd(LCD_ADDRESS);
bool lcd_ready = false;
uint32_t last_lcd_attempt_ms = 0;

char frame[32];
uint8_t frame_size = 0;
bool frame_overflow = false;
bool link_active = false;
uint32_t last_frame_ms = 0;

bool write_line(uint8_t row, const char* text) {
  if (lcd.setCursor(0, row) != 0) {
    return false;
  }
  for (uint8_t column = 0; column < LCD_COLUMNS; ++column) {
    const char character = *text ? *text++ : ' ';
    if (lcd.write(static_cast<uint8_t>(character)) != 1) {
      return false;
    }
  }
  return !Wire.getWireTimeoutFlag();
}

void show_view(const char* first, const char* second) {
  if (!lcd_ready) {
    return;
  }
  Wire.clearWireTimeoutFlag();
  if (!write_line(0, first) || !write_line(1, second)) {
    lcd_ready = false;
    last_lcd_attempt_ms = millis();
    Serial.println(F("ERROR: comunicacion LCD"));
  }
}

void initialize_lcd() {
  Wire.clearWireTimeoutFlag();
  lcd_ready = lcd.begin(LCD_COLUMNS, LCD_ROWS) == 0 && !Wire.getWireTimeoutFlag();
  last_lcd_attempt_ms = millis();
  if (!lcd_ready) {
    Serial.println(F("ERROR: inicializacion LCD"));
    return;
  }
  show_view("TOKEN HSM", "Esperando ESP32");
}

void process_frame(char* message) {
  if (strncmp(message, "ERR,", 4) == 0) {
    link_active = false;
    show_view("ERROR ESP32", message + 4);
    return;
  }

  // Trama del prototipo de laboratorio: seis dígitos, coma y segundos.
  const char* comma = strchr(message, ',');
  if (!comma || comma - message != 6 || strspn(message, "0123456789") != 6) {
    Serial.println(F("ERROR: trama invalida"));
    return;
  }

  char* end;
  const long seconds = strtol(comma + 1, &end, 10);
  if (end == comma + 1 || *end != '\0' || seconds < 1 || seconds > 30) {
    return;
  }

  char first[LCD_COLUMNS + 1];
  char second[LCD_COLUMNS + 1];
  snprintf(first, sizeof(first), "TOTP: %.6s", message);
  snprintf(second, sizeof(second), "Expira: %02d s", static_cast<int>(seconds));
  show_view(first, second);
  last_frame_ms = millis();
  link_active = true;
}

void receive_frames() {
  while (Serial1.available()) {
    const char character = Serial1.read();
    if (character == '\n') {
      if (frame_size != 0 && !frame_overflow) {
        frame[frame_size] = '\0';
        process_frame(frame);
      }
      frame_size = 0;
      frame_overflow = false;
    } else if (character != '\r') {
      if (frame_size < sizeof(frame) - 1) {
        frame[frame_size++] = character;
      } else {
        frame_overflow = true;
      }
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600);
  pinMode(MEGA_RX, INPUT);
  digitalWrite(MEGA_RX, LOW);

  Wire.begin();
  Wire.setClock(100000);
  Wire.setWireTimeout(I2C_TIMEOUT_US, true);
  initialize_lcd();
}

void loop() {
  receive_frames();
  const uint32_t now_ms = millis();

  if (link_active && now_ms - last_frame_ms > LINK_TIMEOUT_MS) {
    link_active = false;
    show_view("SIN COMUNICACION", "Revisar ESP32");
    Serial.println(F("ERROR: ESP32 sin respuesta"));
  }

  if (!lcd_ready && static_cast<uint32_t>(millis() - last_lcd_attempt_ms) >= LCD_RETRY_MS) {
    initialize_lcd();
  }
}
