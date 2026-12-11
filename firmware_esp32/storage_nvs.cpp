#include "storage_nvs.h"

#include <nvs.h>

namespace token {
namespace {

constexpr char NAMESPACE[] = "token";
constexpr char KEY[] = "record";

}  // namespace

BlobStatus NvsBlobStore::read(RecordBlob& blob) {
  nvs_handle_t handle;
  esp_err_t error = nvs_open(NAMESPACE, NVS_READONLY, &handle);
  size_t size = sizeof(blob);
  if (error == ESP_OK) {
    error = nvs_get_blob(handle, KEY, blob, &size);
    nvs_close(handle);
  }
  switch (error) {
    case ESP_OK:
      return size == sizeof(blob) ? BlobStatus::FOUND : BlobStatus::CORRUPT;
    case ESP_ERR_NVS_NOT_FOUND:
      return BlobStatus::MISSING;
    case ESP_ERR_NVS_INVALID_LENGTH:
    case ESP_ERR_NVS_TYPE_MISMATCH:
      return BlobStatus::CORRUPT;
    default:
      return BlobStatus::IO_ERROR;
  }
}

bool NvsBlobStore::write(const RecordBlob& blob) {
  nvs_handle_t handle;
  if (nvs_open(NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    return false;
  }
  const bool committed = nvs_set_blob(handle, KEY, blob, sizeof(blob)) == ESP_OK
                      && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return committed;
}

}  // namespace token
