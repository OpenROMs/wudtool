#include "wudtool/common.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace wudtool {

namespace {

uint8_t hex_nibble(char c) {
  if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
  if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
  throw Error("invalid hexadecimal character in key");
}

}  // namespace

uint64_t file_size(const fs::path& path) {
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec) throw Error("cannot stat '" + path.string() + "': " + ec.message());
  return size;
}

uint64_t align_up(uint64_t value, uint64_t alignment) {
  if (alignment == 0) return value;
  return (value + alignment - 1) / alignment * alignment;
}

std::string human_size(uint64_t bytes) {
  static const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  double value = static_cast<double>(bytes);
  size_t unit = 0;
  while (value >= 1024.0 && unit + 1 < std::size(units)) {
    value /= 1024.0;
    ++unit;
  }
  std::ostringstream os;
  os << std::fixed << std::setprecision(unit == 0 ? 0 : 2) << value << ' ' << units[unit];
  return os.str();
}

std::string hex_string(const uint8_t* data, size_t size) {
  std::ostringstream os;
  os << std::hex << std::setfill('0');
  for (size_t i = 0; i < size; ++i) os << std::setw(2) << static_cast<unsigned>(data[i]);
  return os.str();
}

std::vector<uint8_t> read_file(const fs::path& path, size_t max_bytes) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error("cannot open '" + path.string() + "' for reading");
  in.seekg(0, std::ios::end);
  const auto end = in.tellg();
  if (end < 0) throw Error("cannot determine size of '" + path.string() + "'");
  size_t size = static_cast<size_t>(end);
  if (max_bytes != 0) size = std::min(size, max_bytes);
  std::vector<uint8_t> data(size);
  in.seekg(0, std::ios::beg);
  if (size != 0 && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
    throw Error("short read from '" + path.string() + "'");
  }
  return data;
}

void write_file(const fs::path& path, const void* data, size_t size) {
  if (path.has_parent_path()) fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) throw Error("cannot open '" + path.string() + "' for writing");
  if (size != 0 && !out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size))) {
    throw Error("short write to '" + path.string() + "'");
  }
}

Key parse_key(std::string_view text) {
  std::string compact;
  compact.reserve(text.size());
  for (char c : text) {
    if (std::isspace(static_cast<unsigned char>(c)) || c == ':' || c == '-') continue;
    compact.push_back(c);
  }
  if (compact.size() != 32) throw Error("key must contain exactly 32 hexadecimal digits");
  Key key{};
  for (size_t i = 0; i < key.size(); ++i) {
    key[i] = static_cast<uint8_t>((hex_nibble(compact[i * 2]) << 4) | hex_nibble(compact[i * 2 + 1]));
  }
  return key;
}

Key load_key_file(const fs::path& path) {
  const auto data = read_file(path);
  if (data.size() == 16) {
    Key key{};
    std::copy(data.begin(), data.end(), key.begin());
    return key;
  }
  std::string text(data.begin(), data.end());
  return parse_key(text);
}

std::optional<Key> try_load_key_file(const fs::path& path) {
  std::error_code ec;
  if (!fs::is_regular_file(path, ec)) return std::nullopt;
  return load_key_file(path);
}

std::optional<Key> resolve_key(const std::optional<std::string>& hex,
                               const std::optional<fs::path>& file,
                               const std::vector<fs::path>& fallbacks) {
  if (hex && !hex->empty()) return parse_key(*hex);
  if (file && !file->empty()) return load_key_file(*file);
  for (const auto& candidate : fallbacks) {
    if (auto key = try_load_key_file(candidate)) return key;
  }
  return std::nullopt;
}

std::vector<uint8_t> ImageReader::read(uint64_t offset, size_t length) {
  std::vector<uint8_t> data(length);
  if (length != 0) read(offset, data.data(), length);
  return data;
}

void copy_image(ImageReader& input, const fs::path& output, ProgressFn progress) {
  if (output.has_parent_path()) fs::create_directories(output.parent_path());
  std::ofstream out(output, std::ios::binary | std::ios::trunc);
  if (!out) throw Error("cannot open '" + output.string() + "' for writing");

  constexpr size_t kChunk = 8 * 1024 * 1024;
  std::vector<uint8_t> buffer(kChunk);
  uint64_t offset = 0;
  const uint64_t total = input.size();
  while (offset < total) {
    const size_t chunk = static_cast<size_t>(std::min<uint64_t>(kChunk, total - offset));
    input.read(offset, buffer.data(), chunk);
    out.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(chunk));
    if (!out) throw Error("write failed for '" + output.string() + "'");
    offset += chunk;
    if (progress) progress(offset, total);
  }
  out.flush();
  if (!out) throw Error("write failed for '" + output.string() + "'");
}

}  // namespace wudtool
