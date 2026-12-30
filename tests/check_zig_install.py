#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify `zig build` installed the public headers, library, and man page."""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def is_shared(name: str) -> bool:
    return (
        name.startswith("libveduta.so")
        or name.startswith("libveduta.dylib")
        or name.startswith("veduta.dll")
        or name.startswith("libveduta.dll")
    )


def is_static(name: str) -> bool:
    return name in ("libveduta.a", "veduta.lib", "libveduta.lib") or (
        name.startswith("libveduta.lib") and not name.endswith(".dll")
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--prefix",
        default="zig-out",
        help="install prefix to verify (default: zig-out)",
    )
    parser.add_argument(
        "--shared",
        choices=("static", "shared"),
        help="require the installed library to be static or shared",
    )
    parser.add_argument(
        "--amalgamation",
        choices=("ON", "OFF"),
        default="OFF",
        help="expect the single-header amalgamation install (default: OFF)",
    )
    args = parser.parse_args()

    out = pathlib.Path(args.prefix)
    if not out.is_absolute():
        out = ROOT / out
    errors = []
    expected_files = [
        (
            "include/veduta.h",
            ROOT / "single_include" / "veduta.h"
            if args.amalgamation == "ON"
            else ROOT / "include" / "veduta.h",
        ),
        ("share/man/man3/veduta.3", ROOT / "man/veduta.3"),
        ("share/veduta/glsl/veduta_defs.glsl", ROOT / "glsl/veduta_defs.glsl"),
        ("share/veduta/glsl/veduta_ray.glsl", ROOT / "glsl/veduta_ray.glsl"),
        ("share/veduta/glsl/veduta_direct.glsl", ROOT / "glsl/veduta_direct.glsl"),
    ]
    if args.amalgamation == "OFF":
        expected_files.append(
            ("include/veduta_defs.inc", ROOT / "include/veduta_defs.inc")
        )
    for relative, source in expected_files:
        installed = out / relative
        if not installed.is_file():
            errors.append(f"missing {out.relative_to(ROOT)}/{relative}"
                          if out.is_relative_to(ROOT)
                          else f"missing {installed}")
        elif installed.read_bytes() != source.read_bytes():
            errors.append(f"installed {relative} does not match source")

    # Zig installs Unix libraries in lib, but Windows DLLs in bin with an
    # import library in lib.
    lib_dirs = [out / "lib", out / "bin"]
    supported_names = (
        "libveduta.a",
        "veduta.lib",
        "libveduta.lib",
        "libveduta.so",
        "libveduta.dylib",
        "veduta.dll",
        "libveduta.dll",
    )
    installed_libs = [
        path
        for directory in lib_dirs
        if directory.is_dir()
        for path in directory.glob("*")
        if path.is_file() and path.name in supported_names
    ]
    if args.shared == "shared":
        candidates = [path for path in installed_libs if is_shared(path.name)]
    elif args.shared == "static":
        candidates = [path for path in installed_libs if is_static(path.name)]
    else:
        candidates = installed_libs
    # Versioned shared-library symlinks are accepted as aliases of the main file.
    if not candidates and args.shared != "static":
        candidates = [
            path
            for directory in lib_dirs
            if directory.is_dir()
            for path in directory.glob("*")
            if path.is_file() and (
                path.name.startswith("libveduta.so.")
                or path.name.startswith("libveduta.dylib.")
            )
        ]

    if len(candidates) != 1:
        errors.append(
            "expected one installed library in "
            f"{' or '.join(str(directory) for directory in lib_dirs)}, "
            f"found {len(candidates)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    label = out.name if out.is_relative_to(ROOT) else str(out)
    print(f"zig install tree verified: {label}/{candidates[0].name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
