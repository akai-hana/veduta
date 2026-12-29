#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify the release version agrees across the header, CMake, Zig, docs, and tests."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def header_version() -> str:
    header = read("include/veduta.h")
    components = []
    for part in ("MAJOR", "MINOR", "PATCH"):
        match = re.search(
            rf"^\s*#define\s+VD_VERSION_{part}\s+(\d+)\s*$", header, re.M
        )
        if match is None:
            raise ValueError(f"missing VD_VERSION_{part}")
        components.append(match.group(1))
    return ".".join(components)


def main() -> int:
    try:
        version = header_version()
    except ValueError as exc:
        print(f"version check failed: {exc}", file=sys.stderr)
        return 1

    checks = {
        "CMakeLists.txt": (
            read("CMakeLists.txt"),
            r"^\s*project\s*\(\s*veduta\b[^)]*\bVERSION\s+(\d+\.\d+\.\d+)",
            re.M,
        ),
        "build.zig.zon": (
            read("build.zig.zon"),
            r'^\s*\.version\s*=\s*"([^"]+)"',
            re.M,
        ),
        "tests/veduta_zig_test.zig": (
            read("tests/veduta_zig_test.zig"),
            r'const expected_version\s*=\s*"([^"]+)"',
            0,
        ),
    }
    errors = []
    for name, (text, pattern, flags) in checks.items():
        match = re.search(pattern, text, flags)
        found = match.group(1) if match else None
        if found != version:
            errors.append(f"{name}={found!r} (expected {version})")

    manpage = read("man/veduta.3")
    marker = f"Veduta {version} is the current release."
    if marker not in manpage:
        errors.append(f"man/veduta.3 missing {marker!r}")

    if errors:
        print("version mismatch: " + ", ".join(errors), file=sys.stderr)
        return 1
    print(f"version consistent: {version}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
