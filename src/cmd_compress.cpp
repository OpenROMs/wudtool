#include "wudtool/commands.h"

#include <iostream>

#include "wudtool/wud.h"
#include "wudtool/wux.h"

namespace wudtool {
namespace {

ProgressFn progress_printer(bool quiet, const char* label) {
  if (quiet) return {};
  return [label](uint64_t done, uint64_t total) {
    if (total == 0) return;
    static uint64_t last_percent = 101;
    const uint64_t percent = done * 100 / total;
    if (percent != last_percent && (percent % 5 == 0 || percent == 100)) {
      last_percent = percent;
      std::cerr << '\r' << label << ' ' << percent << "% (" << human_size(done) << " / "
                << human_size(total) << ')' << std::flush;
      if (percent == 100) std::cerr << '\n';
    }
  };
}

}  // namespace

int cmd_compress(const fs::path& input, const fs::path& output, bool quiet) {
  if (has_wux_magic(input)) {
    throw Error("input is already a .wux image; nothing to compress");
  }
  auto image = open_image(input);
  if (!quiet) {
    std::cerr << "Compressing " << input.string() << " (" << human_size(image->size())
              << ") to " << output.string() << '\n';
  }
  WuxWriter::compress(*image, output, progress_printer(quiet, "compress"));
  if (!quiet) {
    const uint64_t raw = image->size();
    const uint64_t wux = wudtool::file_size(output);
    const double ratio = wux == 0 ? 0.0 : static_cast<double>(raw) / static_cast<double>(wux);
    std::cout << "Wrote " << output.string() << " (" << human_size(wux) << ", "
              << ratio << "x smaller than raw)\n";
  }
  return 0;
}

}  // namespace wudtool
