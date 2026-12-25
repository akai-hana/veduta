#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Embed glsl/*.glsl into src/veduta_glsl.c and optionally verify sync."""

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT / "src" / "veduta_glsl.c"
SOURCES = (
    ("glsl_ray_source", ROOT / "glsl" / "veduta_ray.glsl"),
    ("glsl_direct_source", ROOT / "glsl" / "veduta_direct.glsl"),
)


def c_escape(line: str) -> str:
    return (
        line.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "\\n")
        .replace("\r", "\\r")
        .replace("\t", "\\t")
    )


def render() -> str:
    parts = [
        "/* SPDX-License-Identifier: MPL-2.0 */",
        "/*",
        " * Generated from glsl/veduta_ray.glsl and glsl/veduta_direct.glsl",
        " * by tools/embed_glsl.py; do not edit.",
        " * One C literal per GLSL line stays below the C99 4095-char limit.",
        " */",
        "",
        '#include "veduta.h"',
        "",
    ]

    for name, path in SOURCES:
        text = path.read_text(encoding="utf-8")
        lines = text.splitlines(keepends=True)
        parts.append(f"static const char *const {name} =")
        if not lines:
            parts.append('    "";')
        else:
            for index, line in enumerate(lines):
                suffix = ";" if index == len(lines) - 1 else ""
                parts.append(f'    "{c_escape(line)}"{suffix}')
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
