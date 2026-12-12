#pragma once

#include "wudtool/common.h"

#include <fstream>

namespace wudtool {

class WuxReader : public ImageReader {
 public:
  explicit WuxReader(const fs::path& path);

  uint64_t size() const override { return uncompressed_size_; }
  void read(uint64_t offset, void* out, size_t length) override;

  uint32_t sector_size() const { return sector_size_; }
  uint32_t flags() const { return flags_; }
  size_t sector_count() const { return index_.size(); }

 private:
  fs::path path_;
  mutable std::ifstream file_;
  uint32_t sector_size_ = kSectorSize;
  uint64_t uncompressed_size_ = 0;
  uint32_t flags_ = 0;
  uint64_t sector_data_offset_ = 0;
  std::vector<uint32_t> index_;
};

class WuxWriter {
 public:
  static void compress(ImageReader& input, const fs::path& output, ProgressFn progress = {});
};

}  // namespace wudtool
