#include "wudtool/wud.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>

#include "wudtool/wux.h"

namespace wudtool {
namespace {

std::string lower_copy(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

struct SplitName {
  std::string prefix;
  unsigned number = 0;
};

std::optional<SplitName> parse_split_name(const fs::path& path) {
  const std::string name = lower_copy(path.filename().string());
  static const std::regex pattern(R"(^(.*?)(?:_?part)([0-9]+)\.wud$)");
  std::smatch match;
  if (!std::regex_match(name, match, pattern)) return std::nullopt;
  SplitName result;
  result.prefix = match[1].str();
  result.number = static_cast<unsigned>(std::stoul(match[2].str()));
  return result;
}

std::vector<fs::path> discover_parts(const fs::path& input) {
  const auto split = parse_split_name(input);
  if (!split) return {input};

  const fs::path directory = input.has_parent_path() ? input.parent_path() : fs::path(".");
  std::vector<std::pair<unsigned, fs::path>> found;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(directory, ec)) {
    if (ec) break;
    if (!entry.is_regular_file()) continue;
    const auto candidate = parse_split_name(entry.path());
    if (!candidate || candidate->prefix != split->prefix) continue;
    found.emplace_back(candidate->number, entry.path());
  }
  if (found.empty()) return {input};
  std::sort(found.begin(), found.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<fs::path> parts;
  for (const auto& item : found) parts.push_back(item.second);
  return parts;
}

}  // namespace

WudReader::WudReader(const fs::path& path) : paths_(discover_parts(path)) {
  uint64_t offset = 0;
  for (const auto& part : paths_) {
    auto file = std::make_unique<std::ifstream>(part, std::ios::binary);
    if (!*file) throw Error("cannot open '" + part.string() + "' for reading");
    const uint64_t size = wudtool::file_size(part);
    files_.push_back(std::move(file));
    part_sizes_.push_back(size);
    part_offsets_.push_back(offset);
    offset += size;
  }
  total_size_ = offset;
}

void WudReader::read(uint64_t offset, void* out, size_t length) {
  if (offset >= total_size_ || length == 0) {
    if (length != 0) std::memset(out, 0, length);
    return;
  }
  length = static_cast<size_t>(std::min<uint64_t>(length, total_size_ - offset));
  auto* destination = static_cast<uint8_t*>(out);

  while (length != 0) {
    const auto it = std::upper_bound(part_offsets_.begin(), part_offsets_.end(), offset);
    const size_t index = static_cast<size_t>(it - part_offsets_.begin() - 1);
    const uint64_t within = offset - part_offsets_[index];
    const size_t chunk = static_cast<size_t>(
        std::min<uint64_t>(length, part_sizes_[index] - within));
    auto& file = *files_[index];
    file.clear();
    file.seekg(static_cast<std::streamoff>(within), std::ios::beg);
    file.read(reinterpret_cast<char*>(destination), static_cast<std::streamsize>(chunk));
    if (file.gcount() != static_cast<std::streamsize>(chunk)) {
      throw Error("short read from '" + paths_[index].string() + "'");
    }
    destination += chunk;
    offset += chunk;
    length -= chunk;
  }
}

bool has_wux_magic(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error("cannot open '" + path.string() + "' for reading");
  uint8_t header[8] = {0};
  in.read(reinterpret_cast<char*>(header), sizeof(header));
  if (in.gcount() != static_cast<std::streamsize>(sizeof(header))) return false;
  const uint32_t magic0 = static_cast<uint32_t>(header[0]) |
                          (static_cast<uint32_t>(header[1]) << 8) |
                          (static_cast<uint32_t>(header[2]) << 16) |
                          (static_cast<uint32_t>(header[3]) << 24);
  const uint32_t magic1 = static_cast<uint32_t>(header[4]) |
                          (static_cast<uint32_t>(header[5]) << 8) |
                          (static_cast<uint32_t>(header[6]) << 16) |
                          (static_cast<uint32_t>(header[7]) << 24);
  return magic0 == kWuxMagic0 && magic1 == kWuxMagic1;
}

std::unique_ptr<ImageReader> open_image(const fs::path& path) {
  if (!fs::exists(path)) throw Error("input does not exist: '" + path.string() + "'");
  if (has_wux_magic(path)) return std::make_unique<WuxReader>(path);
  return std::make_unique<WudReader>(path);
}

}  // namespace wudtool
