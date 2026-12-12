#include "firmware_mega.ino"

#include <cstring>

namespace {

using mega::Pattern;
using mega::Rotation;
using mega::View;
using mega::ViewKind;

bool feed(mega::DisplayParser& decoder, const std::string& bytes, View& view) {
  bool accepted = false;
  for (const unsigned char byte : bytes) {
    if (decoder.push(byte, view)) {
      assert(!accepted);
      accepted = true;
    }
  }
  return accepted;
}

std::string padded(const char* text) {
  std::string result(text);
  result.resize(16, ' ');
  return result;
}

void assert_rows(uint8_t expected) {
  for (uint8_t row : MD_MAX72XX::visible) assert(row == expected);
}

void send_at(uint32_t now_ms, const std::string& bytes) {
  clock_ms = now_ms;
  Serial1.input = bytes;
  do {
    loop();
  } while (Serial1.available());
}

void assert_lcd(const char* first, const char* second) {
  assert(hd44780_I2Cexp::lines[0] == padded(first));
  assert(hd44780_I2Cexp::lines[1] == padded(second));
}

void parser_views() {
  const struct {
    const char* frame;
    const char* first;
    const char* second;
    Pattern pattern;
  } cases[] = {
    {"STATE,LOCKED\n", "TOKEN BLOQUEADO", "Pulse encoder", Pattern::OFF},
    {"STATE,UNPROVISIONED\n", "SIN CONFIGURAR", "Modo config", Pattern::OFF},
    {"PIN,0,0\n", "Ingrese PIN", "0___", Pattern::OFF},
    {"PIN,3,9\n", "Ingrese PIN", "***9", Pattern::OFF},
    {"TOTP,000019,1\n", "TOTP: 000019", "Expira: 01 s", Pattern::BAR},
    {"STATE,CONFIRM\n", "Confirmar HMAC?", "Pulse confirmar", Pattern::WAIT},
    {"STATE,PROCESSING\n", "Procesando", "Espere", Pattern::WAIT},
    {"STATE,SUCCESS\n", "Autenticado", "Operacion OK", Pattern::CHECK},
    {"STATE,CONFIG\n", "CONFIGURACION", "Esperando PC", Pattern::OFF},
    {"STATE,CONFIRM_CONFIG\n", "Confirmar config", "Pulse confirmar", Pattern::WAIT},
    {"BLOCK,300\n", "BLOQUEADO", "Espere: 300 s", Pattern::BLOCK},
    {"ERR,RTC\n", "ERROR", "RTC", Pattern::OFF},
    {"ERR,ALREADY_PROVISIONED\n", "ERROR", "ALREADY_PROVISIO", Pattern::OFF},
  };
  mega::DisplayParser decoder;
  View view = {};
  for (const auto& entry : cases) {
    assert(feed(decoder, entry.frame, view));
    const auto output = mega::render(view);
    assert(output.pattern == entry.pattern);
    assert(output.lines[0] == padded(entry.first));
    assert(output.lines[1] == padded(entry.second));
  }

  assert(!feed(decoder, "TOTP,001", view));
  assert(!feed(decoder, "234,09\r", view));
  assert(feed(decoder, "\n", view));
  assert(view.kind == ViewKind::TOTP && std::strcmp(view.text, "001234") == 0 && view.value == 9);
  const char* invalid[] = {
    "\n", "123456,29\n", "STATE,LOCKED,\n", "STATE,UNKNOWN\n", "STATE,LOCK ED\n",
    "STATE,LOCK\rED\n", "STATE,LOCKED\r\r\n", "PIN,4,0\n", "PIN,0,10\n",
    "PIN,00,0\n", "TOTP,12345,10\n", "TOTP,1234567,10\n", "TOTP,12A456,10\n",
    "TOTP,123456,0\n", "TOTP,123456,31\n", "TOTP,123456,+1\n",
    "TOTP,123456,1,2\n", "TOTP,123456,\n", "BLOCK,0\n", "BLOCK,301\n",
    "BLOCK,99999999999999999999\n", "ERR,\n", "ERR,rtc\n", "ERR,RTC,MORE\n",
  };
  for (const char* line : invalid) {
    assert(!feed(decoder, line, view));
    assert(view.kind == ViewKind::TOTP && view.value == 9);
  }
  assert(!feed(decoder, std::string("ERR,RT\0C\n", 9), view));
  assert(!feed(decoder, std::string("ERR,RT") + static_cast<char>(0xA0) + "C\n", view));
  const std::string last_valid = "ERR," + std::string(60, 'A');
  assert(!feed(decoder, last_valid + "STATE,LOCKED\n", view));
  assert(feed(decoder, last_valid + "\r\n", view));
  assert(strlen(view.text) == 16);
  assert(feed(decoder, "STATE,LOCKED\n", view));
}

void timeout_and_cancellation() {
  const uint32_t start_ms = UINT32_MAX - 500;
  clock_ms = start_ms;
  Wire.lcd_address = 0x27;
  setup();
  loop();
  assert_lcd("TOKEN HSM", "Esperando ESP32");
  assert_rows(0);
  send_at(start_ms + 10, "TOTP,001234,1\n");
  assert_lcd("TOTP: 001234", "Expira: 01 s");
  assert_rows(0x01);
  send_at(start_ms + 600, "TOTP,001234,1\n");
  send_at(start_ms + 1009, "");
  assert_lcd("TOTP: 001234", "Expira: 01 s");
  send_at(start_ms + 1010, "");
  assert_lcd("", "");
  assert_rows(0);
  send_at(start_ms + 1100, "TOTP,001234,1\n");
  assert_lcd("", "");
  send_at(start_ms + 1150, "TOTP,001234,30\n");
  assert_lcd("TOTP: 001234", "Expira: 30 s");
  assert_rows(0xff);

  // Ruido, tramas antiguas y fragmentos tampoco renuevan el watchdog.
  send_at(start_ms + 4149, "STATE,WRONG\n123456,29\nSTATE,LOC");
  assert_lcd("TOTP: 001234", "Expira: 28 s");
  send_at(start_ms + 4150, "");
  assert_lcd("SIN COMUNICACION", "Revisar ESP32");
  assert_rows(0);
  send_at(start_ms + 4151, "KED\n");
  assert_lcd("TOKEN BLOQUEADO", "Pulse encoder");

  send_at(start_ms + 4200, "TOTP,987654,15\n");
  assert_rows(0x0f);
  send_at(start_ms + 4201, "STATE,CONFIRM\n");
  assert_lcd("Confirmar HMAC?", "Pulse confirmar");
  send_at(start_ms + 4202, "STATE,LOCKED\n");
  assert_lcd("TOKEN BLOQUEADO", "Pulse encoder");
  assert_rows(0);
  send_at(start_ms + 7202, "");
  assert_lcd("SIN COMUNICACION", "Revisar ESP32");
}

void lcd_recovery() {
  setup();
  loop();
  assert(Serial1.baud == 9600 && gpio_modes[19] == INPUT && gpio_levels[19] == LOW);
  assert(Wire.timeout_us == 25000 && Wire.probes == 16 && !lcd.ready());
  send_at(999, "");
  assert(Wire.probes == 16);
  Wire.probe_timeout = true;
  send_at(1000, "");
  assert(Wire.probes == 17 && !lcd.ready());
  Wire.probe_timeout = false;

  Wire.lcd_address = 0x3f;
  hd44780_I2Cexp::fail_begin = true;
  send_at(2000, "TOTP,123456,30\n");
  assert(!lcd.ready() && hd44780_I2Cexp::attempts == 1);
  assert_rows(0xff);
  hd44780_I2Cexp::fail_begin = false;
  send_at(3000, "STATE,LOCKED\n");
  assert(lcd.ready() && hd44780_I2Cexp::attempts == 2);
  assert(hd44780_I2Cexp::address_used == 0x3f);
  assert_lcd("TOKEN BLOQUEADO", "Pulse encoder");
  assert_rows(0);

  send_at(3001, "TOTP,123456,3\n");
  assert_lcd("TOTP: 123456", "Expira: 03 s");
  hd44780_I2Cexp::fail_write = true;
  send_at(3002, "STATE,LOCKED\n");
  assert(!lcd.ready() && clock_ms == 3027);
  assert_rows(0);
  hd44780_I2Cexp::fail_write = false;
  send_at(4026, "");
  assert(hd44780_I2Cexp::attempts == 2);
  send_at(4027, "");
  assert(lcd.ready() && hd44780_I2Cexp::attempts == 3);
  assert_lcd("TOKEN BLOQUEADO", "Pulse encoder");

  hd44780_I2Cexp::fail_cursor = true;
  send_at(5027, "STATE,LOCKED\n");
  assert(!lcd.ready());  // Incluso si el texto se mantiene igual.
  hd44780_I2Cexp::fail_cursor = false;
  mega::LcdDriver fixed(0x27);
  fixed.begin();
  assert(!fixed.try_initialize());  // El configurado aún no está conectado.
  Wire.lcd_address = 0x27;
  clock_ms += 1000;
  assert(fixed.try_initialize() && hd44780_I2Cexp::address_used == 0x27);
}

void matrix_masks() {
  setup();
  assert(MD_MAX72XX::attempts == 1);
  assert(MD_MAX72XX::controls[MD_MAX72XX::INTENSITY] == 0);
  assert(MD_MAX72XX::controls[MD_MAX72XX::SCANLIMIT] == 7);
  assert(MD_MAX72XX::controls[MD_MAX72XX::DECODE] == MD_MAX72XX::OFF);
  assert(MD_MAX72XX::controls[MD_MAX72XX::TEST] == MD_MAX72XX::OFF);
  assert(MD_MAX72XX::controls[MD_MAX72XX::SHUTDOWN] == MD_MAX72XX::OFF);
  assert_rows(0);

  struct Bar { uint16_t seconds; uint8_t width; uint8_t mask; };
  for (const auto bar : {Bar{30, 8, 0xff}, Bar{15, 4, 0x0f}, Bar{3, 1, 0x01}}) {
    const auto output = mega::render({ViewKind::TOTP, bar.seconds, 0, "123456"});
    assert(output.columns == bar.width);
    matrix.show(output);
    assert_rows(bar.mask);
  }
  mega::MatrixRows rows;
  mega::matrix_rows(Pattern::BAR, 1, Rotation::DEG_90, rows);
  assert(rows[0] == 0xff && rows[7] == 0);
  mega::matrix_rows(Pattern::BAR, 1, Rotation::DEG_270, rows);
  assert(rows[0] == 0 && rows[7] == 0xff);
  mega::matrix_rows(Pattern::BAR, 1, Rotation::DEG_180, rows);
  for (uint8_t row : rows) assert(row == 0x80);
  mega::matrix_rows(Pattern::BLOCK, 0, Rotation::DEG_0, rows);
  for (uint8_t y = 0; y < 8; ++y) assert(rows[y] == ((1 << y) | (0x80 >> y)));
  mega::matrix_rows(Pattern::WAIT, 0, Rotation::DEG_0, rows);
  assert(rows[0] == 0x7e && rows[3] == 0x18 && rows[7] == 0x7e);
  mega::matrix_rows(Pattern::CHECK, 0, Rotation::DEG_0, rows);
  assert(rows[0] == 0 && rows[4] == 0x22);
  mega::matrix_rows(Pattern::OFF, 0, Rotation::DEG_180, rows);
  for (uint8_t row : rows) assert(row == 0);
}

}  // namespace

int main(int argc, char** argv) {
  assert(argc == 2);
  if (strcmp(argv[1], "parser") == 0) parser_views();
  else if (strcmp(argv[1], "timeout") == 0) timeout_and_cancellation();
  else if (strcmp(argv[1], "lcd") == 0) lcd_recovery();
  else if (strcmp(argv[1], "matrix") == 0) matrix_masks();
  else return 1;
}
