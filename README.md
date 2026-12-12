# wudtool

> Clean-room C++17 toolkit for Wii U .wud/.wux disc images.
> Compress, decompress, extract, decrypt, verify.
>
> Maintained under [OpenROMs](https://github.com/OpenROMs). GPL-3.0.
>
> Decryption engine from [VitaSmith/cdecrypt](https://github.com/VitaSmith/cdecrypt) (GPL-3.0).
> .wux format and feature set informed by
> [WudCompress](https://github.com/cemu-project/WudCompress) (Exzap) and
> [JWUDTool](https://github.com/Maschell/JWUDTool) (Maschell) —
> reimplemented independently as neither project ships a license.

`wudtool` is a from-scratch CLI for the Wii U disc-image workflows that used to
require several unrelated tools. The `.wux` reader/writer is implemented from
the public Exzap/WiiBrew format description, not copied from WudCompress. The
decryption path vendors the properly licensed `cdecrypt` engine.

## Features

- `compress` — raw `.wud` or split `game_part1.wud` → sparse `.wux`
- `decompress` — `.wux` → raw `.wud`
- `extract` — NUS-style `title.tmd`, `title.tik`, `title.cert`, `.app`, `.h3`
- `decrypt` — decrypt a GM partition with the vendored `cdecrypt` engine
- `verify` — byte-for-byte comparison of two images

Input auto-detection understands:

- single-file `.wud`
- split dumps named `game_part1.wud`, `game_part2.wud`, ...
- `.wux` files, detected by the `WUX0` magic

## Build

Requirements: CMake 3.20+, a C++17 compiler, and a C compiler for the vendored
`cdecrypt` engine. There are no external runtime dependencies.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/wudtool --help
```

CLI11 is vendored under `vendor/cli11` so the build does not require vcpkg.
`vcpkg.json` is provided for users who prefer a package-manager workflow.

## Commands

### Compress

```sh
wudtool compress -i game.wud -o game.wux
wudtool compress -i game_part1.wud -o game.wux
```

The writer uses 0x8000-byte sectors and deduplicates every repeated sector,
including all-zero sectors. Output is deterministic and compatible with the
reference `.wux` layout: 32-byte header, `uint32` index table, padding to the
next 0x8000 boundary, then the unique sectors.

### Decompress

```sh
wudtool decompress -i game.wux -o game.wud
```

### Extract

```sh
wudtool extract -i game.wud -o extracted --what=all --common-key <32 hex digits>
wudtool extract -i game.wux -o extracted --what=ticket --disc-key-file game.key
```

`--what` accepts `all`, `content`, `ticket`, or `hashes`.

Key handling:

- `--common-key HEX` or `--common-key-file FILE` — Wii U common key. If omitted,
  `common.key` is looked for beside the executable and the input image.
- `--disc-key HEX` or `--disc-key-file FILE` — WUD disc key used for the
  partition table and SI partition. If omitted, `game.key` is looked for beside
  the input image.
  If you pass an explicit disc key, a loose `game.key` is treated as the title
  key instead (matching setups where `game.key` holds the title key).
- `--title-key HEX` or `--title-key-file FILE` — optional; when supplied it
  skips ticket-based title-key derivation.
- `--dev` — use the development common key.

`extract` reads the GM and SI partitions directly. It writes the NUS metadata
and copies each TMD content into `<content-id>.app`. For hash-mode-2 content it
also writes the hash table blocks as `<content-id>.h3`.

### Decrypt

```sh
wudtool decrypt -i game.wud -o decrypted --common-key <32 hex digits>
wudtool decrypt -i game.wux -o decrypted --file '/code/.*'
```

`decrypt` extracts the encrypted NUS files to a temporary directory, runs the
vendored `cdecrypt` engine, and copies the decrypted tree to the output
directory. `--file` filters the copied relative paths with a regular
expression.

### Verify

```sh
wudtool verify game.wud game.wux
```

The command compares logical image bytes, so a `.wud` and the `.wux` produced
from it must be identical. It exits 1 on a mismatch and reports the first
differing offset.

## `.wux` format notes

The public format is a sparse container for raw Wii U disc images:

```text
offset  size  field
0x00    4     magic0 = "WUX0" (little-endian 0x30585557)
0x04    4     magic1 = 0x1099D02E
0x08    4     sector size (0x8000)
0x0C    4     reserved
0x10    8     uncompressed size
0x18    4     flags
0x1C    4     reserved
0x20    4*N   sector index table
align    ...   padding to sector size
align    ...   unique sector data
```

The reference implementation deduplicates all sectors, including zero sectors,
by pointing multiple index entries at one stored zero sector. `wudtool` writes
that compatible layout. Its reader also accepts `0xFFFFFFFF` as a zero-sector
sentinel for containers that use the sentinel variant.

## Licensing

GPL-3.0-or-later. See `LICENSE` and `ATTRIBUTION.md`.

No source code from WudCompress or JWUDTool was copied. Those projects were used
only as format/feature references; `wudtool`'s `.wux` implementation and CLI
were written independently.
