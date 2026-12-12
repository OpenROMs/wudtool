# Changelog

## 0.1.0

- Initial clean-room release.
- Added `.wux` reader/writer with 0x8000-byte sector deduplication.
- Added single-file and split `.wud` readers (`game_part1.wud` auto-discovery).
- Added `compress`, `decompress`, `extract`, `decrypt`, and `verify` commands.
- Vendored VitaSmith/cdecrypt as the GPL-3.0-or-later decryption engine.
- Added GitHub Actions release builds for Linux, Windows, and macOS x86_64.
