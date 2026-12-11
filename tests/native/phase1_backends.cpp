#include <openssl/evp.h>
#include <openssl/hmac.h>

#include "crypto_backend.h"

namespace token {
namespace crypto_backend {

bool hmac_sha1(const Key& key, const uint8_t* message, size_t length, Sha1Mac& mac) {
  unsigned int size = 0;
  return HMAC(EVP_sha1(), key, sizeof(key), message, length, mac, &size) != nullptr
      && size == sizeof(mac);
}

bool derive_pin(const char (&pin)[PIN_LENGTH], const PinSalt& salt, PinVerifier& verifier) {
  return PKCS5_PBKDF2_HMAC(pin, sizeof(pin), salt, sizeof(salt), PIN_KDF_ITERATIONS,
                           EVP_sha256(), sizeof(verifier), verifier) == 1;
}

}  // namespace crypto_backend
}  // namespace token
