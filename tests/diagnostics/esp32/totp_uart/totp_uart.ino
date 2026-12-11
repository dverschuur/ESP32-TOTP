#include <Arduino.h>
#include <driver/i2c.h>
#include <mbedtls/md.h>
#include <time.h>


// ===================================
// CONFIGURACION DE PINES
// ===================================


#define SDA_PIN 21
#define SCL_PIN 22
#define RTC_ADDR 0x68
#define BUS I2C_NUM_0


#define MEGA_TX 17
#define MEGA_BAUD 9600


// Clave publica de prueba RFC 6238
const uint8_t KEY[] = "12345678901234567890";


bool rtcFound = false;
bool busReady = false;


// ===================================
// I2C NATIVO
// ===================================


bool initI2C() {
  i2c_config_t cfg = {};


  cfg.mode = I2C_MODE_MASTER;
  cfg.sda_io_num = SDA_PIN;
  cfg.scl_io_num = SCL_PIN;
  cfg.sda_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.scl_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.master.clk_speed = 100000;


  if (i2c_param_config(BUS, &cfg) != ESP_OK)
    return false;


  return i2c_driver_install(
    BUS, I2C_MODE_MASTER, 0, 0, 0
  ) == ESP_OK;
}


bool writeI2C(
    uint8_t addr,
    const uint8_t* data,
    size_t len) {


  return i2c_master_write_to_device(
    BUS, addr, data, len,
    pdMS_TO_TICKS(100)
  ) == ESP_OK;
}


bool readRTC(
    uint8_t reg,
    uint8_t* data,
    size_t len) {


  return i2c_master_write_read_device(
    BUS, RTC_ADDR, &reg, 1,
    data, len, pdMS_TO_TICKS(100)
  ) == ESP_OK;
}


bool probe(uint8_t addr) {


  i2c_cmd_handle_t cmd = i2c_cmd_link_create();


  if (!cmd) return false;


  i2c_master_start(cmd);
  i2c_master_write_byte(cmd, addr << 1, true);
  i2c_master_stop(cmd);


  esp_err_t result = i2c_master_cmd_begin(
    BUS, cmd, pdMS_TO_TICKS(30)
  );


  i2c_cmd_link_delete(cmd);


  return result == ESP_OK;
}


void scanBus() {


  Serial.println("=== ESCANER I2C ===");


  for (int addr = 8; addr < 120; addr++) {


    if (!probe(addr)) continue;


    Serial.printf("Detectado: 0x%02X\n", addr);


    if (addr == RTC_ADDR)
      rtcFound = true;
  }
}


// ===================================
// RELOJ DS3231
// ===================================


uint8_t fromBCD(uint8_t x) {
  return (x >> 4) * 10 + (x & 0x0F);
}


uint8_t toBCD(uint8_t x) {
  return ((x / 10) << 4) | (x % 10);
}


bool getEpoch(uint64_t& epoch) {


  uint8_t data[7];
  uint8_t status;


  if (!rtcFound ||
      !readRTC(0x00, data, 7) ||
      !readRTC(0x0F, &status, 1))
    return false;


  // OSF: oscilador detenido.
  if (status & 0x80)
    return false;


  struct tm t = {};


  t.tm_sec = fromBCD(data[0] & 0x7F);
  t.tm_min = fromBCD(data[1] & 0x7F);


  // Formato de 12 o 24 horas
  if (data[2] & 0x40) {


    t.tm_hour = fromBCD(data[2] & 0x1F) % 12;


    if (data[2] & 0x20)
      t.tm_hour += 12;


  } else {


    t.tm_hour = fromBCD(data[2] & 0x3F);
  }


  t.tm_mday = fromBCD(data[4] & 0x3F);
  t.tm_mon = fromBCD(data[5] & 0x1F) - 1;
  t.tm_year = 100 + fromBCD(data[6]);


  if (data[5] & 0x80)
    return false;


  if (t.tm_sec > 59 || t.tm_min > 59 ||
      t.tm_hour > 23 || t.tm_mon < 0 ||
      t.tm_mon > 11 || t.tm_mday < 1 ||
      t.tm_mday > 31)
    return false;


  time_t seconds = mktime(&t);


  if (seconds < 0)
    return false;


  epoch = (uint64_t)seconds;


  return true;
}


bool setEpoch(time_t epoch) {


  if (!rtcFound) return false;


  struct tm t = {};


  if (!gmtime_r(&epoch, &t))
    return false;


  uint8_t data[] = {
    0x00,
    toBCD(t.tm_sec),
    toBCD(t.tm_min),
    toBCD(t.tm_hour),
    toBCD(t.tm_wday + 1),
    toBCD(t.tm_mday),
    toBCD(t.tm_mon + 1),
    toBCD(t.tm_year - 100)
  };


  if (!writeI2C(RTC_ADDR, data, sizeof(data)))
    return false;


  uint8_t status;


  if (!readRTC(0x0F, &status, 1))
    return false;


  // Limpiar bandera OSF.
  uint8_t clearOSF[] = {
    0x0F, (uint8_t)(status & 0x7F)
  };


  return writeI2C(
    RTC_ADDR, clearOSF, sizeof(clearOSF)
  );
}


// ===================================
// MOTOR CRIPTOGRAFICO TOTP
// ===================================


int32_t generateTOTP(uint64_t epoch) {


  uint64_t counter = epoch / 30;


  uint8_t message[8];
  uint8_t hash[20];


  // Convertir contador a big-endian.
  for (int i = 7; i >= 0; i--) {
    message[i] = counter & 0xFF;
    counter >>= 8;
  }


  const mbedtls_md_info_t* md =
    mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);


  if (!md) return -1;


  if (mbedtls_md_hmac(
    md, KEY, sizeof(KEY) - 1,
    message, 8, hash
  ) != 0) return -1;


  // Truncamiento dinamico.
  uint8_t offset = hash[19] & 0x0F;


  uint32_t value =
      ((uint32_t)(hash[offset] & 0x7F) << 24)
    | ((uint32_t)hash[offset + 1] << 16)
    | ((uint32_t)hash[offset + 2] << 8)
    |  (uint32_t)hash[offset + 3];


  return value % 1000000;
}


// ===================================
// SETUP
// ===================================


void setup() {


  // UART0: comunicacion con la PC.
  Serial.begin(115200);
  Serial.setTimeout(200);


  // UART2: comunicacion con Arduino Mega.
  Serial2.begin(
    MEGA_BAUD,
    SERIAL_8N1,
    -1,
    MEGA_TX
  );


  // Trabajar siempre en UTC.
  setenv("TZ", "UTC0", 1);
  tzset();


  delay(1000);


  Serial.println("\n=== TOKEN ESP32 + MEGA ===");
  Serial.println("UART2 TX: GPIO17");
  Serial.println("UART2: 9600 baudios");


  busReady = initI2C();


  if (!busReady) {
    Serial.println("ERROR: bus I2C");
    return;
  }


  scanBus();


  Serial.printf(
    "RTC: %s\n",
    rtcFound ? "DETECTADO" : "NO DETECTADO"
  );


  Serial.println(
    generateTOTP(59) == 287082
    ? "PASS: TOTP RFC"
    : "FAIL: TOTP RFC"
  );


  Serial.println("Ajustar hora: T timestamp");
  Serial.println("Enviando TOTP al Mega...");


  delay(1000);
}


// ===================================
// LOOP PRINCIPAL
// ===================================


void loop() {


  if (!busReady) {
    delay(1000);
    return;
  }


  // Recibir comandos desde la PC.
  if (Serial.available()) {


    String cmd = Serial.readStringUntil('\n');
    cmd.trim();


    if (cmd.startsWith("T ")) {


      uint64_t timestamp = strtoull(
        cmd.c_str() + 2, NULL, 10
      );


      if (timestamp >= 946684800ULL &&
          timestamp <= 2145916799ULL &&
          setEpoch((time_t)timestamp)) {


        Serial.println("TIME|OK");


      } else {


        Serial.println("TIME|ERROR");
      }
    }
  }


  // Actualizar una vez por segundo.
  static uint32_t last = 0;


  if (millis() - last < 1000) {
    delay(1);
    return;
  }


  last = millis();


  uint64_t epoch;


  if (!getEpoch(epoch)) {


    Serial.println("RTC ERROR / AJUSTAR UTC");


    Serial2.println("ERR,RTC");


    return;
  }


  int32_t code = generateTOTP(epoch);


  if (code < 0) {


    Serial.println("ERROR CRIPTOGRAFICO");


    Serial2.println("ERR,CRYPTO");


    return;
  }


  int remaining = 30 - (epoch % 30);


  // Mostrar resultados en la PC.
  Serial.printf(
    "UTC=%llu | TOTP=%06ld | Restan=%ds\n",
    (unsigned long long)epoch,
    (long)code,
    remaining
  );


  // NUEVO: enviar TOTP y tiempo al Arduino Mega.
  Serial2.printf(
    "%06ld,%d\n",
    (long)code,
    remaining
  );
}
