#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify `zig build` installed the header, static library, and man page."""

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "zig-out"


def main() -> int:
    errors = []
    for relative in ("include/veduta.h", "share/man/man3/veduta.3"):
        installed = OUT / relative
        source = ROOT / ("include/veduta.h" if relative.startswith("include/") else "man/veduta.3")
        if not installed.is_file():
            errors.append(f"missing zig-out/{relative}")
        elif installed.read_bytes() != source.read_bytes():
            errors.append(f"zig-out/{relative} does not match source")

    lib_dir = OUT / "lib"
    libraries = [
        path
        for path in lib_dir.glob("*") if path.is_file()
        and path.name in ("libveduta.a", "veduta.lib", "libveduta.lib")
    ] if lib_dir.is_dir() else []
    if len(libraries) != 1:
        errors.append(f"expected one installed static library in zig-out/lib, found {len(libraries)}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    print(f"zig install tree verified: {libraries[0].name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
