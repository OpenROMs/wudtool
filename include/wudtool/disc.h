#pragma once

#include "wudtool/common.h"

namespace wudtool {

struct DiscKeys {
  std::optional<Key> common_key;
  std::optional<Key> disc_key;
  std::optional<Key> title_key;
  bool dev = false;
};

struct PartitionInfo {
  std::string name;
  uint64_t base = 0;
  uint32_t index = 0;
};

class DiscExtractor {
 public:
  DiscExtractor(ImageReader& image, DiscKeys keys);

  const std::vector<PartitionInfo>& partitions() const { return partitions_; }

  // Writes NUS-style files: title.tmd, title.tik, title.cert and
  // <content-id>.app / <content-id>.h3 from the first GM partition.
  // what: all | content | ticket | hashes
  void extract_nus(const fs::path& output, const std::string& what);

  // Extracts encrypted NUS files to a temporary directory, runs the
  // vendored cdecrypt engine, then copies the decrypted tree to output.
  // When regex is set, only matching relative paths are copied.
  void decrypt(const fs::path& output, const std::optional<std::string>& regex);

 private:
  void load_partitions();
  Key resolve_title_key(const std::vector<uint8_t>& ticket) const;
  const PartitionInfo& find_partition(const std::string& prefix) const;

  ImageReader& image_;
  DiscKeys keys_;
  Key disc_key_{};
  std::vector<PartitionInfo> partitions_;
};

}  // namespace wudtool
