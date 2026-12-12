#include "wudtool/disc.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <regex>
#include <sstream>
#include <system_error>

#include "aes.h"
#include "cdecrypt.h"
#include "sha1.h"

namespace wudtool {
namespace {

constexpr uint32_t kPartitionTableMagic = 0xCCA6E67B;
constexpr uint32_t kDiscHeaderMagic = 0xCC549EB9;
constexpr uint64_t kPartitionTableOffset = 0x18000;
constexpr uint32_t kFstMagic = 0x46535400;
constexpr uint32_t kHashBlockSize = 0x10000;
constexpr uint32_t kHashTableSize = 0x400;
constexpr uint32_t kHashDataSize = 0xFC00;

uint16_t be16(const uint8_t* p) {
  return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t be32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint64_t be64(const uint8_t* p) {
  return (static_cast<uint64_t>(be32(p)) << 32) | be32(p + 4);
}

std::string trim_name(const uint8_t* data, size_t size) {
  size_t length = 0;
  while (length < size && data[length] != 0) ++length;
  return std::string(reinterpret_cast<const char*>(data), length);
}

class AesDecryptor {
 public:
  explicit AesDecryptor(const Key& key) {
    if (aes_setkey_dec(&context_, key.data(), 128) != 0) {
      throw Error("failed to initialize AES key");
    }
  }

  void cbc(const uint8_t iv[16], const uint8_t* input, uint8_t* output, size_t length) {
    uint8_t local_iv[16];
    std::memcpy(local_iv, iv, sizeof(local_iv));
    if (aes_crypt_cbc(&context_, AES_DECRYPT, length, local_iv, input, output) != 0) {
      throw Error("AES-CBC decryption failed");
    }
  }

  std::vector<uint8_t> cbc(const uint8_t iv[16], const std::vector<uint8_t>& input) {
    std::vector<uint8_t> output(input.size());
    if (!input.empty()) cbc(iv, input.data(), output.data(), input.size());
    return output;
  }

 private:
  aes_context context_{};
};

struct Cluster {
  uint32_t offset = 0;
  uint32_t size = 0;
  uint8_t hash_mode = 0;
};

struct Entry {
  std::string path;
  bool directory = false;
  uint32_t offset = 0;
  uint32_t size = 0;
  uint16_t cluster = 0;
};

class Volume {
 public:
  Volume(ImageReader& image, uint64_t base, const Key& key)
      : image_(image), base_(base), key_(key) {
    const auto header = image_.read(base_, 0x40);
    const uint32_t fst_size = be32(header.data() + 0x14);
    const uint32_t fst_sector = be32(header.data() + 0x18);
    if (fst_size == 0 || fst_size > 256u * 1024u * 1024u) {
      throw Error("invalid partition FST size");
    }
    const uint64_t fst_offset = base_ + static_cast<uint64_t>(fst_sector) * kSectorSize;
    const uint64_t padded = align_up(fst_size, 16);
    const auto encrypted = image_.read(fst_offset, static_cast<size_t>(padded));
    AesDecryptor aes(key_);
    const uint8_t zero_iv[16] = {0};
    fst_ = aes.cbc(zero_iv, encrypted);
    fst_.resize(fst_size);
    parse_fst();
  }

  const std::vector<Cluster>& clusters() const { return clusters_; }
  const std::vector<Entry>& entries() const { return entries_; }

  const Entry* find(const std::string& path) const {
    for (const auto& entry : entries_) {
      if (!entry.directory && entry.path == path) return &entry;
    }
    return nullptr;
  }

  const Entry* find_suffix(const std::string& suffix) const {
    for (const auto& entry : entries_) {
      if (entry.directory || entry.path.size() < suffix.size()) continue;
      if (entry.path.compare(entry.path.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return &entry;
      }
    }
    return nullptr;
  }

  std::vector<uint8_t> read_all(const Entry& entry) const {
    std::ostringstream out(std::ios::out | std::ios::binary);
    extract(entry, out);
    const std::string value = out.str();
    return std::vector<uint8_t>(value.begin(), value.end());
  }

  void extract(const Entry& entry, std::ostream& output) const {
    if (entry.directory) return;
    if (entry.cluster >= clusters_.size()) throw Error("file references an invalid cluster");
    const Cluster& cluster = clusters_[entry.cluster];
    if (cluster.hash_mode <= 1) {
      extract_raw(entry, cluster, output);
    } else if (cluster.hash_mode == 2) {
      extract_hashed(entry, cluster, output);
    } else {
      throw Error("unsupported FST hash mode " + std::to_string(cluster.hash_mode));
    }
  }

 private:
  void parse_fst() {
    if (fst_.size() < 0x20 || be32(fst_.data()) != kFstMagic) {
      throw Error("bad FST magic (wrong disc/title key?)");
    }
    const uint32_t cluster_count = be32(fst_.data() + 8);
    if (cluster_count > 4096 ||
        0x20 + static_cast<uint64_t>(cluster_count) * 0x20 > fst_.size()) {
      throw Error("invalid FST cluster table");
    }
    clusters_.resize(cluster_count);
    for (uint32_t i = 0; i < cluster_count; ++i) {
      const uint8_t* p = fst_.data() + 0x20 + static_cast<size_t>(i) * 0x20;
      clusters_[i].offset = be32(p);
      clusters_[i].size = be32(p + 4);
      clusters_[i].hash_mode = p[20];
    }

    const uint64_t file_table = 0x20 + static_cast<uint64_t>(cluster_count) * 0x20;
    if (file_table + 0x10 > fst_.size()) throw Error("invalid FST file table");
    const uint32_t entry_count = be32(fst_.data() + file_table + 8);
    if (entry_count > 1000000 ||
        file_table + static_cast<uint64_t>(entry_count) * 16 > fst_.size()) {
      throw Error("invalid FST entry table");
    }
    const uint64_t names_offset = file_table + static_cast<uint64_t>(entry_count) * 16;

    struct StackEntry {
      uint32_t index;
      uint32_t next;
      std::string prefix;
    };
    std::vector<StackEntry> stack;
    stack.push_back({0, entry_count, ""});

    for (uint32_t i = 0; i < entry_count; ++i) {
      while (!stack.empty() && i >= stack.back().next) stack.pop_back();
      if (stack.empty()) throw Error("corrupt FST directory stack");
      const uint8_t* p = fst_.data() + file_table + static_cast<size_t>(i) * 16;
      const uint32_t type_name = be32(p);
      const uint32_t name_offset = type_name & 0xFFFFFF;
      if (names_offset + name_offset >= fst_.size()) throw Error("invalid FST name offset");
      const std::string name =
          trim_name(fst_.data() + names_offset + name_offset,
                    fst_.size() - names_offset - name_offset);
      if (i == 0) continue;
      std::string path = stack.back().prefix + name;
      if (!path.empty() && path.front() == '/') path.erase(path.begin());
      if (path.empty()) continue;

      Entry entry;
      entry.path = path;
      entry.directory = ((type_name >> 24) & 1) != 0;
      if (entry.directory) {
        entries_.push_back(entry);
        stack.push_back({i, be32(p + 8), path + "/"});
      } else {
        entry.offset = be32(p + 4);
        entry.size = be32(p + 8);
        entry.cluster = be16(p + 14);
        entries_.push_back(entry);
      }
    }
  }

  void read_raw(uint64_t offset, uint8_t* data, size_t size) const {
    image_.read(base_ + offset, data, size);
  }

  void extract_raw(const Entry& entry, const Cluster& cluster, std::ostream& output) const {
    const uint64_t cluster_base = static_cast<uint64_t>(cluster.offset) * kSectorSize;
    const uint64_t first_sector = entry.offset / kSectorSize;
    uint64_t position = first_sector * kSectorSize;
    const uint64_t end = static_cast<uint64_t>(entry.offset) + entry.size;

    uint8_t iv[16] = {0};
    if (first_sector == 0) {
      iv[0] = static_cast<uint8_t>(entry.cluster >> 8);
      iv[1] = static_cast<uint8_t>(entry.cluster);
    } else {
      read_raw(cluster_base + position - 16, iv, sizeof(iv));
    }

    AesDecryptor aes(key_);
    std::vector<uint8_t> encrypted;
    std::vector<uint8_t> decrypted;
    while (position < end) {
      const uint64_t remaining = end - position;
      const size_t chunk = static_cast<size_t>(
          align_up(std::min<uint64_t>(remaining, 8 * 1024 * 1024), kSectorSize));
      encrypted.resize(chunk);
      decrypted.resize(chunk);
      read_raw(cluster_base + position, encrypted.data(), chunk);
      aes.cbc(iv, encrypted.data(), decrypted.data(), chunk);

      const uint64_t low = position < entry.offset ? entry.offset - position : 0;
      const uint64_t high = std::min<uint64_t>(end - position, chunk);
      if (high > low) {
        output.write(reinterpret_cast<const char*>(decrypted.data() + low),
                     static_cast<std::streamsize>(high - low));
      }
      position += chunk;
    }
  }

  void extract_hashed(const Entry& entry, const Cluster& cluster, std::ostream& output) const {
    const uint64_t cluster_base = static_cast<uint64_t>(cluster.offset) * kSectorSize;
    uint64_t block = entry.offset / kHashDataSize;
    uint32_t within = entry.offset % kHashDataSize;
    uint64_t left = entry.size;
    AesDecryptor aes(key_);
    const uint8_t zero_iv[16] = {0};

    while (left != 0) {
      std::vector<uint8_t> raw(kHashBlockSize);
      read_raw(cluster_base + block * kHashBlockSize, raw.data(), raw.size());
      const std::vector<uint8_t> hashes =
          aes.cbc(zero_iv, std::vector<uint8_t>(raw.begin(), raw.begin() + kHashTableSize));
      const size_t h0_offset = static_cast<size_t>((block % 16) * 20);
      const uint8_t* h0 = hashes.data() + h0_offset;

      std::vector<uint8_t> encrypted(raw.begin() + kHashTableSize, raw.end());
      std::vector<uint8_t> plain(kHashDataSize);
      aes.cbc(h0, encrypted.data(), plain.data(), plain.size());

      uint8_t digest[20];
      sha1(plain.data(), plain.size(), digest);
      if (std::memcmp(digest, h0, sizeof(digest)) != 0) {
        throw Error("H0 hash mismatch while reading '" + entry.path + "'");
      }

      const size_t available = kHashDataSize - within;
      const size_t take = static_cast<size_t>(std::min<uint64_t>(left, available));
      output.write(reinterpret_cast<const char*>(plain.data() + within),
                   static_cast<std::streamsize>(take));
      left -= take;
      within = 0;
      ++block;
    }
  }

  ImageReader& image_;
  uint64_t base_;
  Key key_;
  std::vector<uint8_t> fst_;
  std::vector<Cluster> clusters_;
  std::vector<Entry> entries_;
};

fs::path make_temp_dir() {
  std::random_device device;
  std::mt19937_64 generator(device());
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::ostringstream name;
    name << "wudtool-" << stamp << '-' << (generator() & 0xFFFFFFFFu);
    const fs::path path = fs::temp_directory_path() / name.str();
    std::error_code ec;
    if (fs::create_directory(path, ec)) return path;
  }
  throw Error("could not create a temporary directory");
}

class TempDir {
 public:
  TempDir() : path_(make_temp_dir()) {}
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
  }
  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

void copy_matching_files(const fs::path& source, const fs::path& target,
                         const std::regex& pattern) {
  size_t matches = 0;
  for (const auto& item : fs::recursive_directory_iterator(source)) {
    if (!item.is_regular_file()) continue;
    const std::string relative = fs::relative(item.path(), source).generic_string();
    if (!std::regex_search(relative, pattern) && !std::regex_search("/" + relative, pattern)) {
      continue;
    }
    const fs::path destination = target / relative;
    fs::create_directories(destination.parent_path());
    fs::copy_file(item.path(), destination, fs::copy_options::overwrite_existing);
    ++matches;
  }
  if (matches == 0) throw Error("no decrypted files matched the supplied --file regex");
}

void write_range(ImageReader& image, uint64_t offset, uint64_t size, const fs::path& output) {
  if (output.has_parent_path()) fs::create_directories(output.parent_path());
  std::ofstream out(output, std::ios::binary | std::ios::trunc);
  if (!out) throw Error("cannot open '" + output.string() + "' for writing");
  constexpr size_t kChunk = 8 * 1024 * 1024;
  std::vector<uint8_t> buffer(kChunk);
  uint64_t done = 0;
  while (done < size) {
    const size_t chunk = static_cast<size_t>(std::min<uint64_t>(kChunk, size - done));
    image.read(offset + done, buffer.data(), chunk);
    out.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(chunk));
    if (!out) throw Error("write failed for '" + output.string() + "'");
    done += chunk;
  }
}

struct TmdContent {
  uint32_t id = 0;
  uint16_t index = 0;
  uint64_t size = 0;
};

std::vector<TmdContent> parse_tmd(const std::vector<uint8_t>& tmd) {
  if (tmd.size() < 0x1E4) throw Error("title.tmd is too short");
  const uint16_t count = be16(tmd.data() + 0x1DE);
  if (0x1E4 + static_cast<uint64_t>(count) * 0x30 > tmd.size()) {
    throw Error("title.tmd content table is truncated");
  }
  std::vector<TmdContent> contents;
  contents.reserve(count);
  for (uint16_t i = 0; i < count; ++i) {
    const uint8_t* p = tmd.data() + 0x1E4 + static_cast<size_t>(i) * 0x30;
    TmdContent content;
    content.id = be32(p);
    content.index = be16(p + 4);
    content.size = be64(p + 8);
    contents.push_back(content);
  }
  return contents;
}

}  // namespace

DiscExtractor::DiscExtractor(ImageReader& image, DiscKeys keys)
    : image_(image), keys_(std::move(keys)) {
  if (!keys_.disc_key) {
    throw Error(
        "a disc key is required to read the WUD partition table "
        "(pass --disc-key, --title-key, or place game.key next to the image)");
  }
  disc_key_ = *keys_.disc_key;
  load_partitions();
}

void DiscExtractor::load_partitions() {
  const auto header = image_.read(0x10000, 4);
  if (be32(header.data()) != kDiscHeaderMagic) {
    throw Error("input is not a Wii U WUD/WUX disc image (missing header B magic)");
  }

  const auto encrypted = image_.read(kPartitionTableOffset, kSectorSize);
  AesDecryptor aes(disc_key_);
  const uint8_t zero_iv[16] = {0};
  const auto table = aes.cbc(zero_iv, encrypted);
  if (be32(table.data()) != kPartitionTableMagic) {
    throw Error("partition table did not decrypt (wrong disc key)");
  }

  const uint32_t count = be32(table.data() + 0x1C);
  if (count == 0 || count > 64) throw Error("invalid partition count in WUD");
  partitions_.clear();
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* entry = table.data() + 0x800 + static_cast<size_t>(i) * 0x80;
    PartitionInfo info;
    info.name = trim_name(entry, 31);
    info.base = static_cast<uint64_t>(be32(entry + 0x20)) * kSectorSize;
    info.index = i;
    if (info.base == 0 || info.base >= image_.size()) continue;
    partitions_.push_back(info);
  }
  if (partitions_.empty()) throw Error("no usable partitions found in WUD");
}

const PartitionInfo& DiscExtractor::find_partition(const std::string& prefix) const {
  for (const auto& partition : partitions_) {
    if (partition.name.rfind(prefix, 0) == 0) return partition;
  }
  throw Error("no " + prefix + " partition found in WUD");
}

Key DiscExtractor::resolve_title_key(const std::vector<uint8_t>& ticket) const {
  if (keys_.title_key) return *keys_.title_key;
  if (ticket.size() < 0x1E4) throw Error("title.tik is too short");
  Key common{};
  if (keys_.common_key) {
    common = *keys_.common_key;
  } else {
    const auto* key = cdecrypt_common_key(keys_.dev ? 1 : 0);
    std::copy(key, key + 16, common.begin());
  }

  Key title_id{};
  std::copy(ticket.begin() + 0x1DC, ticket.begin() + 0x1E4, title_id.begin());
  Key encrypted{};
  std::copy(ticket.begin() + 0x1BF, ticket.begin() + 0x1CF, encrypted.begin());
  uint8_t iv[16] = {0};
  std::copy(title_id.begin(), title_id.end(), iv);
  Key title_key{};
  AesDecryptor aes(common);
  aes.cbc(iv, encrypted.data(), title_key.data(), title_key.size());
  return title_key;
}

void DiscExtractor::extract_nus(const fs::path& output, const std::string& what) {
  const std::string mode = what.empty() ? "all" : what;
  if (mode != "all" && mode != "content" && mode != "ticket" && mode != "hashes") {
    throw Error("--what must be one of: all, content, ticket, hashes");
  }

  const PartitionInfo* gm = nullptr;
  for (const auto& partition : partitions_) {
    if (partition.name.rfind("GM", 0) == 0) {
      gm = &partition;
      break;
    }
  }
  if (gm == nullptr) throw Error("no GM partition found in WUD");
  const PartitionInfo& si = find_partition("SI");

  Volume si_volume(image_, si.base, disc_key_);
  std::ostringstream prefix;
  prefix << std::hex << std::setw(2) << std::setfill('0') << gm->index;
  const std::string partition_prefix = prefix.str() + "/";

  const Entry* tmd_entry = si_volume.find(partition_prefix + "title.tmd");
  if (tmd_entry == nullptr) tmd_entry = si_volume.find_suffix("title.tmd");
  const Entry* tik_entry = si_volume.find(partition_prefix + "title.tik");
  if (tik_entry == nullptr) tik_entry = si_volume.find_suffix("title.tik");
  if (tmd_entry == nullptr || tik_entry == nullptr) {
    throw Error("SI partition does not contain title.tmd/title.tik");
  }

  const auto tmd = si_volume.read_all(*tmd_entry);
  const auto tik = si_volume.read_all(*tik_entry);
  fs::create_directories(output);
  if (mode == "all" || mode == "ticket") {
    write_file(output / "title.tmd", tmd.data(), tmd.size());
    write_file(output / "title.tik", tik.data(), tik.size());
    if (const Entry* cert = si_volume.find_suffix("title.cert")) {
      const auto data = si_volume.read_all(*cert);
      write_file(output / "title.cert", data.data(), data.size());
    } else if (const Entry* cert = si_volume.find_suffix("cert")) {
      const auto data = si_volume.read_all(*cert);
      write_file(output / "title.cert", data.data(), data.size());
    }
  }
  if (mode == "ticket") return;

  const Key title_key = resolve_title_key(tik);
  Volume gm_volume(image_, gm->base, title_key);
  const auto contents = parse_tmd(tmd);

  for (size_t i = 0; i < contents.size(); ++i) {
    const auto& content = contents[i];
    size_t cluster_index = content.index;
    if (cluster_index >= gm_volume.clusters().size()) cluster_index = i;
    if (cluster_index >= gm_volume.clusters().size()) {
      throw Error("TMD content has no matching GM cluster");
    }
    const Cluster& cluster = gm_volume.clusters()[cluster_index];
    const uint64_t content_offset =
        gm->base + static_cast<uint64_t>(cluster.offset) * kSectorSize;
    if (content_offset + content.size > image_.size()) {
      throw Error("TMD content extends beyond the disc image");
    }

    std::ostringstream name;
    name << std::hex << std::setw(8) << std::setfill('0') << content.id;
    if (mode == "all" || mode == "content") {
      write_range(image_, content_offset, content.size, output / (name.str() + ".app"));
    }
    if (cluster.hash_mode == 2) {
      const fs::path h3_path = output / (name.str() + ".h3");
      if (h3_path.has_parent_path()) fs::create_directories(h3_path.parent_path());
      std::ofstream h3(h3_path, std::ios::binary | std::ios::trunc);
      if (!h3) throw Error("cannot open '" + h3_path.string() + "' for writing");
      AesDecryptor aes(title_key);
      const uint8_t zero_iv[16] = {0};
      const uint64_t blocks = (content.size + kHashBlockSize - 1) / kHashBlockSize;
      for (uint64_t block = 0; block < blocks; ++block) {
        const uint64_t block_offset = content_offset + block * kHashBlockSize;
        if (block_offset + kHashTableSize > image_.size()) break;
        const auto encrypted_hashes = image_.read(block_offset, kHashTableSize);
        const auto hashes = aes.cbc(zero_iv, encrypted_hashes);
        h3.write(reinterpret_cast<const char*>(hashes.data()),
                 static_cast<std::streamsize>(hashes.size()));
      }
    }
  }
}

void DiscExtractor::decrypt(const fs::path& output, const std::optional<std::string>& regex) {
  TempDir temp;
  const fs::path nus = temp.path() / "nus";
  extract_nus(nus, "all");

  fs::path decrypted = output;
  std::optional<TempDir> decrypted_temp;
  if (regex) {
    decrypted_temp.emplace();
    decrypted = decrypted_temp->path() / "decrypted";
  }

  std::string program = "wudtool";
  std::string input = nus.string();
  std::string target = decrypted.string();
  char* argv[] = {program.data(), input.data(), target.data(), nullptr};
  const int result = cdecrypt_run(3, argv);
  if (result != EXIT_SUCCESS) {
    throw Error("cdecrypt failed with exit code " + std::to_string(result));
  }

  if (regex) {
    copy_matching_files(decrypted, output, std::regex(*regex));
  }
}

}  // namespace wudtool
