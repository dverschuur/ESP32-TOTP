#include "crypto_backend.h"

#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

namespace token {
namespace crypto_backend {

bool hmac_sha1(const Key& key, const uint8_t* message, size_t length, Sha1Mac& mac) {
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
  return md != nullptr && mbedtls_md_hmac(md, key, sizeof(key), message, length, mac) == 0;
}

bool derive_pin(const char (&pin)[PIN_LENGTH], const PinSalt& salt, PinVerifier& verifier) {
  return mbedtls_pkcs5_pbkdf2_hmac_ext(
      MBEDTLS_MD_SHA256, reinterpret_cast<const uint8_t*>(pin), sizeof(pin), salt,
      sizeof(salt), PIN_KDF_ITERATIONS, sizeof(verifier), verifier) == 0;
}

}  // namespace crypto_backend
}  // namespace token
