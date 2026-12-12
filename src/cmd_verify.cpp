#include "wudtool/commands.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <vector>

#include "wudtool/wud.h"

namespace wudtool {

int cmd_verify(const fs::path& first, const fs::path& second, bool quiet) {
  auto a = open_image(first);
  auto b = open_image(second);
  if (a->size() != b->size()) {
    std::cout << "DIFFERENT: sizes are " << a->size() << " and " << b->size() << " bytes\n";
    return 1;
  }
  constexpr size_t kChunk = 4 * 1024 * 1024;
  std::vector<uint8_t> left(kChunk);
  std::vector<uint8_t> right(kChunk);
  uint64_t offset = 0;
  while (offset < a->size()) {
    const size_t chunk = static_cast<size_t>(std::min<uint64_t>(kChunk, a->size() - offset));
    a->read(offset, left.data(), chunk);
    b->read(offset, right.data(), chunk);
    if (std::memcmp(left.data(), right.data(), chunk) != 0) {
      for (size_t i = 0; i < chunk; ++i) {
        if (left[i] != right[i]) {
          std::cout << "DIFFERENT: first mismatch at byte " << (offset + i) << " (0x"
                    << std::hex << (offset + i) << std::dec << ")\n";
          break;
        }
      }
      return 1;
    }
    offset += chunk;
    if (!quiet) std::cerr << "\rverify " << (offset * 100 / a->size()) << '%' << std::flush;
  }
  if (!quiet) std::cerr << "\rverify 100%\n";
  std::cout << "IDENTICAL: both images contain " << a->size() << " identical bytes\n";
  return 0;
}

}  // namespace wudtool
