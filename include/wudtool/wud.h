#pragma once

#include "wudtool/common.h"

#include <fstream>

namespace wudtool {

class WudReader : public ImageReader {
 public:
  explicit WudReader(const fs::path& path);

  uint64_t size() const override { return total_size_; }
  void read(uint64_t offset, void* out, size_t length) override;

  const std::vector<fs::path>& parts() const { return paths_; }

 private:
  std::vector<fs::path> paths_;
  std::vector<std::unique_ptr<std::ifstream>> files_;
  std::vector<uint64_t> part_sizes_;
  std::vector<uint64_t> part_offsets_;
  uint64_t total_size_ = 0;
};

// Opens a .wud, split .wud (game_part1.wud), or .wux image.
std::unique_ptr<ImageReader> open_image(const fs::path& path);

bool has_wux_magic(const fs::path& path);

}  // namespace wudtool
