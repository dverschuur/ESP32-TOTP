#pragma once

#include <stddef.h>

#include "config.h"

namespace token {

struct RtcSnapshot;
using Key = uint8_t[KEY_SIZE];
using Sha1Mac = uint8_t[20];
using PinSalt = uint8_t[PIN_SALT_SIZE];
using PinVerifier = uint8_t[PIN_VERIFIER_SIZE];

struct TotpCode {
  char code[TOTP_DIGITS + 1];
  uint64_t step;
  uint8_t remaining_s;
};

bool hmac_sha1(const Key& key, const uint8_t* message, size_t length, Sha1Mac& mac);
bool auth_mac(const Key& key, const uint8_t (&id)[8], const uint8_t (&nonce)[16],
              Sha1Mac& mac);
bool generate_totp(const Key& key, const RtcSnapshot& rtc, TotpCode& result);
bool derive_pin(const char (&pin)[PIN_LENGTH], const PinSalt& salt, PinVerifier& verifier);
bool constant_equal(const uint8_t* left, const uint8_t* right, size_t length);
void wipe(void* data, size_t length);

}  // namespace token
