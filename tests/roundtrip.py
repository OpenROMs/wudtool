#!/usr/bin/env python3
import os
import pathlib
import subprocess
import sys
import tempfile

SECTOR = 0x8000


def main() -> int:
    exe = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        raw = tmp / "fake.wud"
        wux = tmp / "fake.wux"
        out = tmp / "fake.out.wud"
        with raw.open("wb") as f:
            for i in range(256):
                if i < 4 or i in (30, 31, 200):
                    f.write(os.urandom(SECTOR))
                else:
                    f.write(b"\0" * SECTOR)
        subprocess.run([str(exe), "compress", "-q", "-i", str(raw), "-o", str(wux)], check=True)
        subprocess.run([str(exe), "decompress", "-q", "-i", str(wux), "-o", str(out)], check=True)
        if raw.read_bytes() != out.read_bytes():
            raise SystemExit("round-trip output differs from input")
        if wux.stat().st_size >= raw.stat().st_size:
            raise SystemExit("sparse compression did not reduce the file size")
        subprocess.run([str(exe), "verify", "-q", str(raw), str(out)], check=True)
    print("round-trip OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
