#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace wudtool {

namespace fs = std::filesystem;

constexpr uint32_t kSectorSize = 0x8000;
constexpr uint32_t kWuxMagic0 = 0x30585557;  // "WUX0" on disk (little-endian)
constexpr uint32_t kWuxMagic1 = 0x1099D02E;
constexpr uint32_t kWuxZeroSentinel = 0xFFFFFFFF;

class Error : public std::runtime_error {
 public:
  explicit Error(const std::string& message) : std::runtime_error(message) {}
};

using Key = std::array<uint8_t, 16>;
using ProgressFn = std::function<void(uint64_t done, uint64_t total)>;

uint64_t file_size(const fs::path& path);
uint64_t align_up(uint64_t value, uint64_t alignment);
std::string human_size(uint64_t bytes);
std::string hex_string(const uint8_t* data, size_t size);
std::vector<uint8_t> read_file(const fs::path& path, size_t max_bytes = 0);
void write_file(const fs::path& path, const void* data, size_t size);

Key parse_key(std::string_view text);
Key load_key_file(const fs::path& path);
std::optional<Key> try_load_key_file(const fs::path& path);

// Reads a key from an explicit hex string, an explicit file, or a fallback
// filename beside the input/binary. Returns nullopt when nothing was supplied.
std::optional<Key> resolve_key(const std::optional<std::string>& hex,
                               const std::optional<fs::path>& file,
                               const std::vector<fs::path>& fallbacks);

class ImageReader {
 public:
  virtual ~ImageReader() = default;
  virtual uint64_t size() const = 0;
  virtual void read(uint64_t offset, void* out, size_t length) = 0;

  std::vector<uint8_t> read(uint64_t offset, size_t length);
};

void copy_image(ImageReader& input, const fs::path& output, ProgressFn progress = {});

}  // namespace wudtool
