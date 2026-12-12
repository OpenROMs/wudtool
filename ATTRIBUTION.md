# Attribution

**cdecrypt** (vendored decryption engine)
Copyright (c) 2013-2015 crediar, 2020-2022 VitaSmith
License: GPL-3.0-or-later
Source: https://github.com/VitaSmith/cdecrypt

The vendored copy under `vendor/cdecrypt` is used as a static library
(`cdecrypt_core`). The only changes are build/refactor plumbing:

- `main_utf8()` was renamed to `cdecrypt_run()` and the `CALL_MAIN` macro
  invocation was removed so the engine can be linked into `wudtool`.
- A small `cdecrypt.h` declares `cdecrypt_run()` and
  `cdecrypt_common_key()`.
- A `CMakeLists.txt` builds `cdecrypt.c`, `aes.c`, `sha1.c`, and `util.c` as a
  static library.

The decryption algorithms and their behavior are unchanged.

**Format/feature reference (no code copied)**

.wux sparse container format originally designed by Exzap,
reference implementation: https://github.com/cemu-project/WudCompress
(no license specified — format understanding only, reimplemented
independently)

CLI feature set informed by JWUDTool by Maschell:
https://github.com/Maschell/JWUDTool
(no license specified — UX/feature reference only, no code copied)

**CLI11** (vendored command-line parser)
Copyright (c) 2017-2024 University of Cincinnati, developed by Henry Schreiner
under NSF AWARD 1414736
License: BSD-3-Clause
Source: https://github.com/CLIUtils/CLI11

**Additional format references**

- Wii U disc/FST layout notes from the public WiiBrew/community documentation
  and Cemu's public FST notes.
- `.wux` header/index layout validated with black-box byte comparisons against
  files produced by the reference reader/writer behavior.

`wudtool` does not include or link any code from WudCompress or JWUDTool.
