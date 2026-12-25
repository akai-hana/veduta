#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Write embedded GLSL snippets via test_veduta and validate with glslang."""

from __future__ import annotations

import argparse
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent


def find_validator() -> str | None:
    configured = os.environ.get("GLSLANG_VALIDATOR")
    if configured:
        resolved = shutil.which(configured)
        if resolved:
            return resolved
        path = pathlib.Path(configured)
        if path.is_file():
            return str(path)
        raise FileNotFoundError(
            f"GLSLANG_VALIDATOR is not an executable or file: {configured}"
        )
    return shutil.which("glslangValidator") or shutil.which("glslang")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("test_binary", help="path to the built test_veduta executable")
    args = parser.parse_args()

    test_binary = pathlib.Path(args.test_binary)
    if not test_binary.is_file():
        print(f"test binary not found: {test_binary}", file=sys.stderr)
        return 1
    try:
        validator = find_validator()
    except FileNotFoundError as exc:
        print(exc, file=sys.stderr)
        return 1
    if validator is None:
        print(
            "SKIP: glslangValidator/glslang not found; install glslang or set "
            "GLSLANG_VALIDATOR",
            file=sys.stderr,
        )
        return 0

    with tempfile.TemporaryDirectory(prefix="veduta-glsl-") as tmp:
        tmp_dir = pathlib.Path(tmp)
        subprocess.run(
            [str(test_binary), "--write-glsl", str(tmp_dir)], check=True
        )
        for name in ("veduta_ray.frag", "veduta_direct.vert"):
            shader = tmp_dir / name
            if not shader.is_file():
                print(f"generated shader missing: {shader}", file=sys.stderr)
                return 1
            subprocess.run([validator, str(shader)], check=True)
    print("GLSL snippets validated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
