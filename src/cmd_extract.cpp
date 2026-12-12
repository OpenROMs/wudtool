#include "wudtool/commands.h"

#include <iostream>

#include "wudtool/disc.h"
#include "wudtool/wud.h"

namespace wudtool {
namespace {

std::vector<fs::path> key_fallbacks(const fs::path& input, const fs::path& exe_dir,
                                    const std::string& name) {
  std::vector<fs::path> paths;
  paths.push_back(exe_dir / name);
  if (input.has_parent_path()) paths.push_back(input.parent_path() / name);
  paths.push_back(name);
  return paths;
}

}  // namespace

DiscKeys build_disc_keys(const fs::path& input, const fs::path& exe_dir,
                         const KeyOptions& options) {
  DiscKeys keys;
  keys.dev = options.dev;
  keys.common_key = resolve_key(options.common_key, options.common_key_file,
                                key_fallbacks(input, exe_dir, "common.key"));

  const bool explicit_disc_key = options.disc_key || options.disc_key_file;
  if (explicit_disc_key) {
    keys.disc_key = resolve_key(options.disc_key, options.disc_key_file, {});
    // With an explicit disc key, a loose game.key is most likely the title key.
    auto title_paths = key_fallbacks(input, exe_dir, "title.key");
    const auto game_paths = key_fallbacks(input, exe_dir, "game.key");
    title_paths.insert(title_paths.end(), game_paths.begin(), game_paths.end());
    keys.title_key = resolve_key(options.title_key, options.title_key_file, title_paths);
  } else {
    keys.disc_key = resolve_key({}, {}, key_fallbacks(input, exe_dir, "game.key"));
    keys.title_key = resolve_key(options.title_key, options.title_key_file,
                                 key_fallbacks(input, exe_dir, "title.key"));
  }
  if (!keys.disc_key && keys.title_key) keys.disc_key = keys.title_key;
  return keys;
}

int cmd_extract(const fs::path& input, const fs::path& output, const std::string& what,
                const fs::path& exe_dir, const KeyOptions& keys, bool quiet) {
  auto image = open_image(input);
  DiscExtractor extractor(*image, build_disc_keys(input, exe_dir, keys));
  if (!quiet) {
    std::cerr << "Partitions:";
    for (const auto& partition : extractor.partitions()) {
      std::cerr << ' ' << partition.name << "@0x" << std::hex << partition.base << std::dec;
    }
    std::cerr << '\n';
  }
  extractor.extract_nus(output, what);
  if (!quiet) std::cout << "Extracted " << what << " files to " << output.string() << '\n';
  return 0;
}

}  // namespace wudtool
