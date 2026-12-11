#include <Arduino.h>
#include <avr/io.h>
#include <util/twi.h>
#include <string.h>
#include <stdlib.h>


uint8_t lcdAddr = 0;
bool lcdReady = false;


char trama[32];
uint8_t indexTrama = 0;
bool overflowTrama = false;


unsigned long ultimaRecepcion = 0;
bool comunicacionActiva = false;


// ===================================
// I2C NATIVO DEL ATMEGA2560
// ===================================


void initI2C() {


  pinMode(20, INPUT_PULLUP);
  pinMode(21, INPUT_PULLUP);


  TWSR = 0;


  // Frecuencia I2C de 100 kHz
  TWBR = ((F_CPU / 100000UL) - 16) / 2;


  TWCR = (1 << TWEN);
}


bool waitTWI() {


  unsigned long inicio = micros();


  while (!(TWCR & (1 << TWINT))) {


    if (micros() - inicio > 10000UL)
      return false;
  }


  return true;
}


void stopI2C() {


  TWCR = (1 << TWINT)
       | (1 << TWEN)
       | (1 << TWSTO);


  unsigned long inicio = micros();


  while (TWCR & (1 << TWSTO)) {


    if (micros() - inicio > 10000UL) {
      TWCR = 0;
      TWCR = (1 << TWEN);
      break;
    }
  }
}


bool startI2C(uint8_t address) {


  TWCR = (1 << TWINT)
       | (1 << TWSTA)
       | (1 << TWEN);


  if (!waitTWI()) return false;


  if (TW_STATUS != TW_START &&
      TW_STATUS != TW_REP_START)
    return false;


  TWDR = address << 1;


  TWCR = (1 << TWINT)
       | (1 << TWEN);


  if (!waitTWI()) return false;


  return TW_STATUS == TW_MT_SLA_ACK;
}


bool writeI2C(uint8_t address, uint8_t data) {


  if (!startI2C(address)) {
    stopI2C();
    return false;
  }


  TWDR = data;


  TWCR = (1 << TWINT)
       | (1 << TWEN);


  bool ok = waitTWI();


  if (ok)
    ok = TW_STATUS == TW_MT_DATA_ACK;


  stopI2C();


  return ok;
}


// ===================================
// ESCANER I2C
// ===================================


void scanI2C() {


  Serial.println("=== ESCANER I2C ===");


  for (uint8_t addr = 8; addr < 120; addr++) {


    bool found = startI2C(addr);


    stopI2C();


    if (found) {


      Serial.print("Detectado: 0x");
      Serial.println(addr, HEX);


      if ((addr >= 0x20 && addr <= 0x27) ||
          (addr >= 0x38 && addr <= 0x3F)) {


        if (lcdAddr == 0)
          lcdAddr = addr;
      }
    }
  }
}


// ===================================
// CONTROL LCD PCF8574 + HD44780
// ===================================


void lcdExpander(uint8_t value) {


  if (!lcdAddr) return;


  if (!writeI2C(lcdAddr, value))
    lcdReady = false;
}


void lcdNibble(uint8_t nibble, bool rs) {


  uint8_t value =
    (nibble & 0xF0) | 0x08 | (rs ? 1 : 0);


  lcdExpander(value);
  lcdExpander(value | 0x04);


  delayMicroseconds(2);


  lcdExpander(value);


  delayMicroseconds(50);
}


void lcdSend(uint8_t value, bool rs) {


  lcdNibble(value & 0xF0, rs);
  lcdNibble((value << 4) & 0xF0, rs);
}


void lcdCommand(uint8_t command) {


  lcdSend(command, false);
}


void lcdLine(uint8_t row, const char* text) {


  if (!lcdReady) return;


  lcdCommand(row == 0 ? 0x80 : 0xC0);


  size_t len = strlen(text);


  for (uint8_t i = 0; i < 16; i++) {


    lcdSend(i < len ? text[i] : ' ', true);
  }
}


void initLCD() {


  if (!lcdAddr) {


    Serial.println("ERROR: LCD no detectado");


    return;
  }


  lcdReady = true;


  delay(50);


  lcdNibble(0x30, false);
  delay(5);


  lcdNibble(0x30, false);
  delay(5);


  lcdNibble(0x30, false);
  delay(1);


  lcdNibble(0x20, false);


  // LCD 16x2, modo 4 bits.
  lcdCommand(0x28);
  lcdCommand(0x08);
  lcdCommand(0x01);


  delay(3);


  lcdCommand(0x06);
  lcdCommand(0x0C);


  lcdLine(0, "TOKEN HSM");
  lcdLine(1, "Esperando ESP32");


  if (lcdReady) {


    Serial.print("LCD inicializado: 0x");
    Serial.println(lcdAddr, HEX);


  } else {


    Serial.println("ERROR: comunicacion LCD");
  }
}


// ===================================
// PROCESAR DATOS DEL ESP32
// ===================================


void procesarTrama(char* mensaje) {


  Serial.print("RX ESP32: ");
  Serial.println(mensaje);


  if (strncmp(mensaje, "ERR,", 4) == 0) {


    lcdLine(0, "ERROR ESP32");
    lcdLine(1, mensaje + 4);


    comunicacionActiva = false;


    return;
  }


  // Formato esperado: 123456,29


  char* coma = strchr(mensaje, ',');


  if (!coma || coma - mensaje != 6) {


    Serial.println("ERROR: trama invalida");


    return;
  }


  for (uint8_t i = 0; i < 6; i++) {


    if (mensaje[i] < '0' || mensaje[i] > '9')
      return;
  }


  *coma = '\0';


  char* fin;
  long segundos = strtol(coma + 1, &fin, 10);


  if (fin == coma + 1 || *fin != '\0' ||
      segundos < 1 || segundos > 30)
    return;


  char linea1[17];
  char linea2[17];


  snprintf(
    linea1, sizeof(linea1),
    "TOTP: %s", mensaje
  );


  snprintf(
    linea2, sizeof(linea2),
    "Expira: %02d s", (int)segundos
  );


  lcdLine(0, linea1);
  lcdLine(1, linea2);


  ultimaRecepcion = millis();
  comunicacionActiva = true;
}


// ===================================
// SETUP
// ===================================


void setup() {


  // Comunicacion con la PC
  Serial.begin(115200);


  // Comunicacion con el ESP32
  Serial1.begin(9600);


  pinMode(19, INPUT);
  digitalWrite(19, LOW);


  Serial.println("=== MEGA TOKEN HSM ===");


  initI2C();
  scanI2C();
  initLCD();


  Serial.println("Esperando datos del ESP32...");
}


// ===================================
// LOOP PRINCIPAL
// ===================================


void loop() {


  while (Serial1.available()) {


    char c = Serial1.read();


    if (c == '\n') {


      if (indexTrama > 0 && !overflowTrama) {


        trama[indexTrama] = '\0';


        procesarTrama(trama);
      }


      indexTrama = 0;
      overflowTrama = false;


    } else if (c != '\r') {


      if (indexTrama < sizeof(trama) - 1) {


        trama[indexTrama++] = c;


      } else {


        overflowTrama = true;
      }
    }
  }


  // No mostrar un TOTP antiguo si
  // se pierde la comunicacion.


  if (comunicacionActiva &&
      millis() - ultimaRecepcion > 3000UL) {


    comunicacionActiva = false;


    lcdLine(0, "SIN COMUNICACION");
    lcdLine(1, "Revisar ESP32");


    Serial.println("ERROR: ESP32 sin respuesta");
  }
}
