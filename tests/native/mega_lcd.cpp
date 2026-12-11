#include "firmware_mega.ino"

int main() {
  lcd.connected = false;
  setup();
  assert(Serial.baud == 115200 && Serial1.baud == 9600 && Wire.timeout_us == 25000);
  assert(lcd.attempts == 1 && !lcd_ready);
  clock_ms = 999;
  loop();
  assert(lcd.attempts == 1);

  lcd.connected = true;
  clock_ms = 1000;
  loop();
  assert(lcd.attempts == 2 && lcd_ready && lcd.lines[1] == "Esperando ESP32 ");

  // UART con línea parcial y CRLF. Un mensaje inválido no renueva la vigencia.
  Serial1.input = "001234,";
  loop();
  assert(!link_active);
  Serial1.input = "09\r\n";
  loop();
  assert(lcd.lines[0] == "TOTP: 001234    " && lcd.lines[1] == "Expira: 09 s    ");
  clock_ms = 4000;
  Serial1.input = "001234,31\n" + std::string(32, '1') + "\n";
  loop();
  assert(link_active && last_frame_ms == 1000);
  ++clock_ms;
  loop();
  assert(!link_active && lcd.lines[0] == "SIN COMUNICACION");

  // Un fallo al escribir la vista de timeout no dispara otra inicialización inmediata.
  Serial1.input = "001234,30\n";
  loop();
  lcd.fail_write = true;
  clock_ms += 3001;
  loop();
  assert(!lcd_ready && lcd.attempts == 2);
  lcd.fail_write = false;
  clock_ms += 1000;
  loop();
  assert(lcd.attempts == 3 && lcd_ready && lcd.lines[1] == "Esperando ESP32 ");

  clock_ms = UINT32_MAX - 1;
  Serial1.input = "001234,28\n";
  loop();
  clock_ms = 2999;
  loop();
  assert(!link_active && lcd.lines[0] == "SIN COMUNICACION");

  Serial1.input = "ERR,RTC\n";
  loop();
  assert(lcd.lines[0] == "ERROR ESP32     " && lcd.lines[1] == "RTC             ");
}
