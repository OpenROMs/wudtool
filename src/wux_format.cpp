#include "wudtool/wux.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <unordered_map>

#include "sha1.h"

namespace wudtool {
namespace {

uint32_t read_u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t read_u64(const uint8_t* p) {
  return static_cast<uint64_t>(read_u32(p)) | (static_cast<uint64_t>(read_u32(p + 4)) << 32);
}

void write_u32(std::ostream& out, uint32_t value) {
  std::array<uint8_t, 4> bytes = {static_cast<uint8_t>(value),
                                  static_cast<uint8_t>(value >> 8),
                                  static_cast<uint8_t>(value >> 16),
                                  static_cast<uint8_t>(value >> 24)};
  out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

void write_u64(std::ostream& out, uint64_t value) {
  write_u32(out, static_cast<uint32_t>(value));
  write_u32(out, static_cast<uint32_t>(value >> 32));
}

std::string digest_key(const uint8_t* digest, size_t size) {
  return std::string(reinterpret_cast<const char*>(digest), size);
}

}  // namespace

WuxReader::WuxReader(const fs::path& path) : path_(path), file_(path, std::ios::binary) {
  if (!file_) throw Error("cannot open '" + path.string() + "' for reading");

  uint8_t header[32];
  file_.read(reinterpret_cast<char*>(header), sizeof(header));
  if (file_.gcount() != static_cast<std::streamsize>(sizeof(header))) {
    throw Error("'" + path.string() + "' is too short to be a WUX image");
  }

  const uint32_t magic0 = read_u32(header);
  const uint32_t magic1 = read_u32(header + 4);
  if (magic0 != kWuxMagic0 || magic1 != kWuxMagic1) {
    throw Error("'" + path.string() + "' does not have a WUX header");
  }

  sector_size_ = read_u32(header + 8);
  uncompressed_size_ = read_u64(header + 16);
  flags_ = read_u32(header + 24);
  if (sector_size_ < 0x100 || sector_size_ > 0x10000000) {
    throw Error("invalid WUX sector size in '" + path.string() + "'");
  }

  const uint64_t sector_count = (uncompressed_size_ + sector_size_ - 1) / sector_size_;
  if (sector_count > std::numeric_limits<uint32_t>::max()) {
    throw Error("WUX sector table is too large");
  }
  index_.resize(static_cast<size_t>(sector_count));
  file_.seekg(32, std::ios::beg);
  if (!index_.empty()) {
    file_.read(reinterpret_cast<char*>(index_.data()),
               static_cast<std::streamsize>(index_.size() * sizeof(uint32_t)));
    if (file_.gcount() != static_cast<std::streamsize>(index_.size() * sizeof(uint32_t))) {
      throw Error("truncated WUX sector table in '" + path.string() + "'");
    }
  }
  sector_data_offset_ = align_up(32 + index_.size() * sizeof(uint32_t), sector_size_);
}

void WuxReader::read(uint64_t offset, void* out, size_t length) {
  if (offset >= uncompressed_size_ || length == 0) {
    if (length != 0) std::memset(out, 0, length);
    return;
  }
  length = static_cast<size_t>(std::min<uint64_t>(length, uncompressed_size_ - offset));
  auto* destination = static_cast<uint8_t*>(out);

  while (length != 0) {
    const uint64_t sector = offset / sector_size_;
    const uint32_t within = static_cast<uint32_t>(offset % sector_size_);
    const size_t chunk = static_cast<size_t>(std::min<uint64_t>(length, sector_size_ - within));
    const uint32_t index = index_[static_cast<size_t>(sector)];

    if (index == kWuxZeroSentinel) {
      std::memset(destination, 0, chunk);
    } else {
      const uint64_t source = sector_data_offset_ + static_cast<uint64_t>(index) * sector_size_ + within;
      file_.clear();
      file_.seekg(static_cast<std::streamoff>(source), std::ios::beg);
      file_.read(reinterpret_cast<char*>(destination), static_cast<std::streamsize>(chunk));
      if (file_.gcount() != static_cast<std::streamsize>(chunk)) {
        throw Error("truncated WUX sector data in '" + path_.string() + "'");
      }
    }

    destination += chunk;
    offset += chunk;
    length -= chunk;
  }
}

void WuxWriter::compress(ImageReader& input, const fs::path& output, ProgressFn progress) {
  if (output.has_parent_path()) fs::create_directories(output.parent_path());

  const uint64_t input_size = input.size();
  const uint64_t sector_count = (input_size + kSectorSize - 1) / kSectorSize;
  if (sector_count > std::numeric_limits<uint32_t>::max()) {
    throw Error("input is too large for the WUX sector table");
  }
  const uint64_t index_bytes = sector_count * sizeof(uint32_t);
  const uint64_t sector_data_offset = align_up(32 + index_bytes, kSectorSize);

  std::fstream out(output, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
  if (!out) throw Error("cannot open '" + output.string() + "' for writing");

  std::vector<uint32_t> index(static_cast<size_t>(sector_count), 0);
  std::unordered_map<std::string, uint32_t> seen;
  seen.reserve(static_cast<size_t>(std::min<uint64_t>(sector_count, 1u << 20)));

  std::vector<uint8_t> sector(kSectorSize, 0);
  uint32_t unique_count = 0;
  out.seekp(static_cast<std::streamoff>(sector_data_offset), std::ios::beg);

  for (uint64_t i = 0; i < sector_count; ++i) {
    const uint64_t offset = i * kSectorSize;
    const size_t bytes = static_cast<size_t>(std::min<uint64_t>(kSectorSize, input_size - offset));
    std::fill(sector.begin(), sector.end(), 0);
    input.read(offset, sector.data(), bytes);

    uint8_t digest[20];
    sha1(sector.data(), sector.size(), digest);
    const std::string key = digest_key(digest, sizeof(digest));
    const auto it = seen.find(key);
    if (it != seen.end()) {
      index[static_cast<size_t>(i)] = it->second;
    } else {
      index[static_cast<size_t>(i)] = unique_count;
      seen.emplace(key, unique_count);
      out.write(reinterpret_cast<const char*>(sector.data()), static_cast<std::streamsize>(sector.size()));
      if (!out) throw Error("write failed for '" + output.string() + "'");
      ++unique_count;
    }

    if (progress) {
      progress(std::min<uint64_t>((i + 1) * kSectorSize, input_size), input_size);
    }
  }

  out.flush();
  if (!out) throw Error("write failed for '" + output.string() + "'");

  out.seekp(0, std::ios::beg);
  write_u32(out, kWuxMagic0);
  write_u32(out, kWuxMagic1);
  write_u32(out, kSectorSize);
  write_u32(out, 0);
  write_u64(out, input_size);
  write_u32(out, 0);
  write_u32(out, 0);
  if (index_bytes != 0) {
    out.write(reinterpret_cast<const char*>(index.data()), static_cast<std::streamsize>(index_bytes));
  }
  out.flush();
  if (!out) throw Error("write failed for '" + output.string() + "'");
}

}  // namespace wudtool
