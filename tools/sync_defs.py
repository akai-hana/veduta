#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Mirror include/veduta_defs.inc to glsl/veduta_defs.glsl and verify sync."""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "include" / "veduta_defs.inc"
DEFAULT_OUTPUT = ROOT / "glsl" / "veduta_defs.glsl"


def render() -> str:
    return MANIFEST.read_text(encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify the GLSL definitions file matches the manifest",
    )
    parser.add_argument(
        "output",
        nargs="?",
        type=pathlib.Path,
        default=DEFAULT_OUTPUT,
        help=f"generated GLSL definitions (default: {DEFAULT_OUTPUT})",
    )
    args = parser.parse_args()
    expected = render()
    if args.check:
        try:
            actual = args.output.read_text(encoding="utf-8")
        except OSError as exc:
            print(f"GLSL definitions check failed: {exc}", file=sys.stderr)
            return 1
        if actual != expected:
            print(
                "GLSL definitions drift detected: run python3 tools/sync_defs.py",
                file=sys.stderr,
            )
            return 1
        print("GLSL definitions are in sync with the shared manifest")
        return 0
    args.output.write_text(expected, encoding="utf-8", newline="\n")
    print(f"wrote {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
