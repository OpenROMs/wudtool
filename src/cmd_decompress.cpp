#include "wudtool/commands.h"

#include <iostream>

#include "wudtool/wud.h"

namespace wudtool {
namespace {

ProgressFn progress_printer(bool quiet) {
  if (quiet) return {};
  return [](uint64_t done, uint64_t total) {
    if (total == 0) return;
    static uint64_t last_percent = 101;
    const uint64_t percent = done * 100 / total;
    if (percent != last_percent && (percent % 5 == 0 || percent == 100)) {
      last_percent = percent;
      std::cerr << "\rdecompress " << percent << "% (" << human_size(done) << " / "
                << human_size(total) << ')' << std::flush;
      if (percent == 100) std::cerr << '\n';
    }
  };
}

}  // namespace

int cmd_decompress(const fs::path& input, const fs::path& output, bool quiet) {
  if (!has_wux_magic(input)) throw Error("input is not a .wux image");
  auto image = open_image(input);
  if (!quiet) {
    std::cerr << "Decompressing " << input.string() << " (" << human_size(image->size())
              << ") to " << output.string() << '\n';
  }
  copy_image(*image, output, progress_printer(quiet));
  if (!quiet) {
    std::cout << "Wrote " << output.string() << " (" << human_size(wudtool::file_size(output)) << ")\n";
  }
  return 0;
}

}  // namespace wudtool
