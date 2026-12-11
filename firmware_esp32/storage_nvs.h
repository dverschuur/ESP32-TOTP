#pragma once

#include "storage.h"

namespace token {

class NvsBlobStore final : public BlobStore {
 public:
  BlobStatus read(RecordBlob& blob) override;
  bool write(const RecordBlob& blob) override;
};

}  // namespace token
