#pragma once

#include "wudtool/common.h"
#include "wudtool/disc.h"

namespace wudtool {

struct KeyOptions {
  std::optional<std::string> common_key;
  std::optional<fs::path> common_key_file;
  std::optional<std::string> title_key;
  std::optional<fs::path> title_key_file;
  std::optional<std::string> disc_key;
  std::optional<fs::path> disc_key_file;
  bool dev = false;
};

DiscKeys build_disc_keys(const fs::path& input, const fs::path& exe_dir,
                         const KeyOptions& options);

int cmd_compress(const fs::path& input, const fs::path& output, bool quiet);
int cmd_decompress(const fs::path& input, const fs::path& output, bool quiet);
int cmd_extract(const fs::path& input, const fs::path& output, const std::string& what,
                const fs::path& exe_dir, const KeyOptions& keys, bool quiet);
int cmd_decrypt(const fs::path& input, const fs::path& output,
                const std::optional<std::string>& file_regex,
                const fs::path& exe_dir, const KeyOptions& keys, bool quiet);
int cmd_verify(const fs::path& first, const fs::path& second, bool quiet);

}  // namespace wudtool
