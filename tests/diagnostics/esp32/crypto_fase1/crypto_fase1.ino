// Autoprueba de mbedTLS con fixtures públicas. Usar solo como diagnóstico.
#include <Arduino.h>
#include <string.h>

#include "crypto.h"
#include "rtc.h"

namespace {

bool check_hmac() {
  token::Key key;
  memset(key, 0x0B, sizeof(key));
  const uint8_t message[] = "Hi There";
  const token::Sha1Mac expected = {
    0xb6, 0x17, 0x31, 0x86, 0x55, 0x05, 0x72, 0x64, 0xe2, 0x8b,
    0xc0, 0xb6, 0xfb, 0x37, 0x8c, 0x8e, 0xf1, 0x46, 0xbe, 0x00,
  };
  token::Sha1Mac actual;
  return token::hmac_sha1(key, message, sizeof(message) - 1, actual)
      && token::constant_equal(actual, expected, sizeof(actual));
}

bool check_totp() {
  token::Key key;
  memcpy(key, "12345678901234567890", sizeof(key));
  constexpr uint64_t epochs[] = {
    59, 1111111109, 1111111111, 1234567890, 2000000000, 20000000000,
  };
  constexpr char expected[][7] = {
    "287082", "081804", "050471", "005924", "279037", "353130",
  };
  token::TotpCode actual;
  for (size_t i = 0; i < sizeof(epochs) / sizeof(epochs[0]); ++i) {
    if (!token::generate_totp(key, {epochs[i], true, 0}, actual)
        || strcmp(actual.code, expected[i]) != 0) {
      return false;
    }
  }
  return true;
}

bool check_pbkdf2() {
  token::PinSalt salt;
  for (uint8_t i = 0; i < sizeof(salt); ++i) salt[i] = i;
  const char pin[] = {'0', '1', '2', '3'};
  const token::PinVerifier expected = {
    0xc0, 0x47, 0xef, 0x9e, 0xcf, 0xc7, 0xb3, 0xb8,
    0x54, 0x17, 0x7b, 0xe9, 0x3b, 0xc6, 0xdf, 0xd0,
    0x88, 0xab, 0x5d, 0x58, 0x1f, 0xda, 0x5b, 0x00,
    0x8f, 0x04, 0x03, 0xf9, 0x1d, 0x50, 0x2b, 0x1e,
  };
  token::PinVerifier actual;
  return token::derive_pin(pin, salt, actual)
      && token::constant_equal(actual, expected, sizeof(actual));
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println(check_hmac() ? "PASS HMAC" : "FAIL HMAC");
  Serial.println(check_totp() ? "PASS TOTP" : "FAIL TOTP");
  Serial.println(check_pbkdf2() ? "PASS PBKDF2" : "FAIL PBKDF2");
}

void loop() {
  delay(1000);
}
