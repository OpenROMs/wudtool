#include <CLI/CLI.hpp>

#include <filesystem>
#include <iostream>
#include <string>

#include "wudtool/commands.h"

#ifndef WUDTOOL_VERSION
#define WUDTOOL_VERSION "0.1.0"
#endif

namespace {

struct CliKeys {
  std::string common_key;
  std::string common_key_file;
  std::string title_key;
  std::string title_key_file;
  std::string disc_key;
  std::string disc_key_file;
  bool dev = false;
};

void add_key_options(CLI::App* command, CliKeys& keys) {
  command->add_option("--common-key", keys.common_key,
                      "Wii U common key as 32 hexadecimal digits");
  command->add_option("--common-key-file", keys.common_key_file,
                      "File containing the common key (raw 16 bytes or hex)");
  command->add_option("--title-key", keys.title_key,
                      "Title key as 32 hexadecimal digits (skips ticket derivation)");
  command->add_option("--title-key-file", keys.title_key_file,
                      "File containing the title key (raw 16 bytes or hex)");
  command->add_option("--disc-key", keys.disc_key,
                      "Disc key as 32 hexadecimal digits (WUD partition table)");
  command->add_option("--disc-key-file", keys.disc_key_file,
                      "File containing the disc key (raw 16 bytes or hex)");
  command->add_flag("--dev", keys.dev, "Use the development common key");
}

wudtool::KeyOptions to_key_options(const CliKeys& keys) {
  wudtool::KeyOptions options;
  if (!keys.common_key.empty()) options.common_key = keys.common_key;
  if (!keys.common_key_file.empty()) options.common_key_file = keys.common_key_file;
  if (!keys.title_key.empty()) options.title_key = keys.title_key;
  if (!keys.title_key_file.empty()) options.title_key_file = keys.title_key_file;
  if (!keys.disc_key.empty()) options.disc_key = keys.disc_key;
  if (!keys.disc_key_file.empty()) options.disc_key_file = keys.disc_key_file;
  options.dev = keys.dev;
  return options;
}

}  // namespace

int main(int argc, char** argv) {
  CLI::App app{"Clean-room Wii U .wud/.wux disc image toolkit"};
  app.set_version_flag("-V,--version", WUDTOOL_VERSION);
  app.require_subcommand(1);

  std::string compress_input;
  std::string compress_output;
  bool compress_quiet = false;
  auto* compress = app.add_subcommand("compress", "Compress a .wud (or split .wud) to .wux");
  compress->add_option("-i,--input", compress_input, "Input .wud or game_part1.wud")->required();
  compress->add_option("-o,--output", compress_output, "Output .wux path")->required();
  compress->add_flag("-q,--quiet", compress_quiet, "Suppress progress output");

  std::string decompress_input;
  std::string decompress_output;
  bool decompress_quiet = false;
  auto* decompress = app.add_subcommand("decompress", "Decompress a .wux back to .wud");
  decompress->add_option("-i,--input", decompress_input, "Input .wux")->required();
  decompress->add_option("-o,--output", decompress_output, "Output .wud path")->required();
  decompress->add_flag("-q,--quiet", decompress_quiet, "Suppress progress output");

  std::string extract_input;
  std::string extract_output;
  std::string extract_what = "all";
  bool extract_quiet = false;
  CliKeys extract_keys;
  auto* extract = app.add_subcommand("extract", "Extract NUS-style files from GM/SI partitions");
  extract->add_option("-i,--input", extract_input, "Input .wud, .wux, or game_part1.wud")->required();
  extract->add_option("-o,--output", extract_output, "Output directory")->required();
  extract->add_option("--what", extract_what, "all, content, ticket, or hashes")
      ->check(CLI::IsMember({"all", "content", "ticket", "hashes"}))
      ->capture_default_str();
  extract->add_flag("-q,--quiet", extract_quiet, "Suppress progress output");
  add_key_options(extract, extract_keys);

  std::string decrypt_input;
  std::string decrypt_output;
  std::string decrypt_file;
  bool decrypt_quiet = false;
  CliKeys decrypt_keys;
  auto* decrypt = app.add_subcommand("decrypt", "Decrypt a partition with the vendored cdecrypt engine");
  decrypt->add_option("-i,--input", decrypt_input, "Input .wud, .wux, or game_part1.wud")->required();
  decrypt->add_option("-o,--output", decrypt_output, "Output directory")->required();
  decrypt->add_option("--file", decrypt_file, "Only copy decrypted paths matching this regex");
  decrypt->add_flag("-q,--quiet", decrypt_quiet, "Suppress progress output");
  add_key_options(decrypt, decrypt_keys);

  std::string verify_first;
  std::string verify_second;
  bool verify_quiet = false;
  auto* verify = app.add_subcommand("verify", "Compare two images byte-for-byte");
  verify->add_option("image1", verify_first, "First .wud/.wux image")->required();
  verify->add_option("image2", verify_second, "Second .wud/.wux image")->required();
  verify->add_flag("-q,--quiet", verify_quiet, "Suppress progress output");

  app.footer(
      "Examples:\n"
      "  wudtool compress -i game.wud -o game.wux\n"
      "  wudtool decompress -i game.wux -o game.wud\n"
      "  wudtool extract -i game.wud -o out --what=all --common-key <hex>\n"
      "  wudtool decrypt -i game.wux -o out --file '/code/.*'\n"
      "  wudtool verify game.wud game.wux\n");

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError& error) {
    return app.exit(error);
  } catch (const std::exception& error) {
    std::cerr << "wudtool: " << error.what() << '\n';
    return 1;
  }

  try {
    const std::filesystem::path exe_dir =
        std::filesystem::absolute(std::filesystem::path(argv[0])).parent_path();
    if (*compress) {
      return wudtool::cmd_compress(compress_input, compress_output, compress_quiet);
    }
    if (*decompress) {
      return wudtool::cmd_decompress(decompress_input, decompress_output, decompress_quiet);
    }
    if (*extract) {
      return wudtool::cmd_extract(extract_input, extract_output, extract_what, exe_dir,
                                  to_key_options(extract_keys), extract_quiet);
    }
    if (*decrypt) {
      std::optional<std::string> filter;
      if (!decrypt_file.empty()) filter = decrypt_file;
      return wudtool::cmd_decrypt(decrypt_input, decrypt_output, filter, exe_dir,
                                  to_key_options(decrypt_keys), decrypt_quiet);
    }
    if (*verify) {
      return wudtool::cmd_verify(verify_first, verify_second, verify_quiet);
    }
  } catch (const std::exception& error) {
    std::cerr << "wudtool: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
