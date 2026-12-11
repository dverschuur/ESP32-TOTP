#pragma once

#include "crypto.h"

namespace token {
namespace crypto_backend {

bool hmac_sha1(const Key& key, const uint8_t* message, size_t length, Sha1Mac& mac);
bool derive_pin(const char (&pin)[PIN_LENGTH], const PinSalt& salt, PinVerifier& verifier);

}  // namespace crypto_backend
}  // namespace token
