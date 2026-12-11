#include "crypto.h"

#include <string.h>

#include "crypto_backend.h"
#include "rtc.h"

namespace token {

void wipe(void* data, size_t length) {
  volatile uint8_t* bytes = static_cast<volatile uint8_t*>(data);
  while (length-- != 0) {
    *bytes++ = 0;
  }
}

bool constant_equal(const uint8_t* left, const uint8_t* right, size_t length) {
  volatile uint8_t difference = 0;
  for (size_t i = 0; i < length; ++i) {
    difference = static_cast<uint8_t>(difference | (left[i] ^ right[i]));
  }
  return difference == 0;
}

bool hmac_sha1(const Key& key, const uint8_t* message, size_t length, Sha1Mac& mac) {
  if (crypto_backend::hmac_sha1(key, message, length, mac)) {
    return true;
  }
  wipe(mac, sizeof(mac));
  return false;
}

bool auth_mac(const Key& key, const uint8_t (&id)[8], const uint8_t (&nonce)[16],
              Sha1Mac& mac) {
  constexpr char PREFIX[] = "TOKEN-HSM:v1:";
  constexpr size_t PREFIX_SIZE = sizeof(PREFIX) - 1;
  uint8_t message[PREFIX_SIZE + sizeof(id) + sizeof(nonce)];
  memcpy(message, PREFIX, PREFIX_SIZE);
  memcpy(message + PREFIX_SIZE, id, sizeof(id));
  memcpy(message + PREFIX_SIZE + sizeof(id), nonce, sizeof(nonce));
  return hmac_sha1(key, message, sizeof(message), mac);
}

bool generate_totp(const Key& key, const RtcSnapshot& rtc, TotpCode& result) {
  result = {};
  if (!rtc.valid) {
    return false;
  }

  const uint64_t step = rtc.epoch_s / TOTP_PERIOD_S;
  uint64_t counter = step;
  uint8_t message[8];
  for (size_t i = sizeof(message); i > 0; --i) {
    message[i - 1] = static_cast<uint8_t>(counter);
    counter >>= 8;
  }

  Sha1Mac mac;
  if (!hmac_sha1(key, message, sizeof(message), mac)) {
    return false;
  }
  const uint8_t offset = mac[19] & 0x0F;
  uint32_t value = (static_cast<uint32_t>(mac[offset] & 0x7F) << 24)
                 | (static_cast<uint32_t>(mac[offset + 1]) << 16)
                 | (static_cast<uint32_t>(mac[offset + 2]) << 8)
                 | mac[offset + 3];
  wipe(mac, sizeof(mac));

  for (size_t i = TOTP_DIGITS; i > 0; --i) {
    result.code[i - 1] = static_cast<char>('0' + (value % 10));
    value /= 10;
  }
  result.step = step;
  result.remaining_s = TOTP_PERIOD_S - (rtc.epoch_s % TOTP_PERIOD_S);
  return true;
}

bool derive_pin(const char (&pin)[PIN_LENGTH], const PinSalt& salt, PinVerifier& verifier) {
  for (char digit : pin) {
    if (digit < '0' || digit > '9') {
      wipe(verifier, sizeof(verifier));
      return false;
    }
  }
  if (crypto_backend::derive_pin(pin, salt, verifier)) {
    return true;
  }
  wipe(verifier, sizeof(verifier));
  return false;
}

}  // namespace token
