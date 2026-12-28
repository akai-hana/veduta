#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Embed glsl/veduta_defs.glsl + ray/direct snippets into src/veduta_glsl.c."""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT / "src" / "veduta_glsl.c"
SOURCES = (
    (
        "glsl_ray_source",
        (
            ROOT / "glsl" / "veduta_defs.glsl",
            ROOT / "glsl" / "veduta_ray.glsl",
        ),
    ),
    (
        "glsl_direct_source",
        (ROOT / "glsl" / "veduta_direct.glsl",),
    ),
)


def c_char(value: int) -> str:
    if value == 0x0A:
        return "'\\n'"
    if value == 0x0D:
        return "'\\r'"
    if value == 0x09:
        return "'\\t'"
    if value == 0x5C:
        return "'\\\\'"
    if value == 0x27:
        return "'\\''"
    if 0x20 <= value < 0x7F:
        return f"'{chr(value)}'"
    return f"0x{value:02x}"


def render() -> str:
    parts = [
        "/* SPDX-License-Identifier: MPL-2.0 */",
        "/*",
        " * Generated from glsl/veduta_defs.glsl, glsl/veduta_ray.glsl, and",
        " * glsl/veduta_direct.glsl by tools/embed_glsl.py; do not edit.",
        " * Stored as byte arrays so the generated C avoids overlong string",
        " * literals while remaining immutable static data.",
        " */",
        "",
        '#include "veduta.h"',
        "",
    ]

    for name, paths in SOURCES:
        text = ""
        for path in paths:
            text += path.read_text(encoding="utf-8")
        if text and not text.endswith("\n"):
            text += "\n"
        data = text.encode("utf-8")
        parts.append(f"static const char {name}[] = {{")
        line = "    "
        for byte in data:
            token = c_char(byte) + ","
            if len(line) + len(token) > 78:
                parts.append(line.rstrip())
                line = "    "
            line += token
        token = "0x00"
        if len(line) + len(token) > 78:
            parts.append(line.rstrip())
            line = "    "
        line += token
        parts.append(line.rstrip())
        parts.append("};")
        parts.append("")

    parts.extend(
        [
            "const char *vd_glsl_ray(void)",
            "{",
            "    return glsl_ray_source;",
            "}",
            "",
            "const char *vd_glsl_direct(void)",
            "{",
            "    return glsl_direct_source;",
            "}",
            "",
        ]
    )
    return "\n".join(parts)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify the output file matches the GLSL sources without writing",
    )
    parser.add_argument(
        "output",
        nargs="?",
        type=pathlib.Path,
        default=DEFAULT_OUTPUT,
        help=f"generated C file (default: {DEFAULT_OUTPUT})",
    )
    args = parser.parse_args()
    expected = render()
    output = args.output
    if args.check:
        try:
            actual = output.read_text(encoding="utf-8")
        except OSError as exc:
            print(f"GLSL embed check failed: {exc}", file=sys.stderr)
            return 1
        if actual != expected:
            print(
                "GLSL embed drift detected: run python3 tools/embed_glsl.py",
                file=sys.stderr,
            )
            return 1
        print("embedded GLSL is in sync")
        return 0
    output.write_text(expected, encoding="utf-8", newline="\n")
    print(f"wrote {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
