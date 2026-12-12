#include "wudtool/commands.h"

#include <iostream>

#include "wudtool/disc.h"
#include "wudtool/wud.h"

namespace wudtool {

int cmd_decrypt(const fs::path& input, const fs::path& output,
                const std::optional<std::string>& file_regex,
                const fs::path& exe_dir, const KeyOptions& keys, bool quiet) {
  auto image = open_image(input);
  DiscExtractor extractor(*image, build_disc_keys(input, exe_dir, keys));
  if (!quiet) {
    std::cerr << "Decrypting " << input.string() << " to " << output.string();
    if (file_regex) std::cerr << " (filter: " << *file_regex << ')';
    std::cerr << '\n';
  }
  extractor.decrypt(output, file_regex);
  if (!quiet) std::cout << "Decrypted output written to " << output.string() << '\n';
  return 0;
}

}  // namespace wudtool
