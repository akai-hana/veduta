#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify the single-header amalgamation is current and matches the library."""

from __future__ import annotations

import argparse
import os
import pathlib
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent


def compiler_command() -> list[str]:
    configured = os.environ.get("CC", "").strip()
    if configured:
        parts = shlex.split(configured)
        if parts and shutil.which(parts[0]):
            return parts
    for candidate in ("cc", "gcc", "clang"):
        resolved = shutil.which(candidate)
        if resolved:
            return [resolved]
    zig = shutil.which("zig")
    if zig:
        return [zig, "cc"]
    raise RuntimeError("no C compiler found (set CC or install cc/gcc/clang/zig)")


def check_generated() -> None:
    result = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "amalgamate.py"), "--check"],
        cwd=ROOT,
        text=True,
        capture_output=True,
    )
    if result.stdout:
        print(result.stdout, end="")
    if result.returncode != 0:
        if result.stderr:
            print(result.stderr, end="", file=sys.stderr)
        raise SystemExit(result.returncode)


def run_executable(path: pathlib.Path) -> str:
    result = subprocess.run(
        [str(path)], cwd=ROOT, text=True, capture_output=True
    )
    if result.returncode != 0:
        print(result.stdout)
        print(result.stderr, file=sys.stderr)
        raise SystemExit(f"amalgamation smoke executable failed: {path}")
    return result.stdout


def compare_outputs(reference: str, amalgamated: str) -> None:
    if reference == amalgamated:
        print("amalgamation output matches library output")
        return
    limit = min(len(reference), len(amalgamated))
    position = next(
        (index for index in range(limit) if reference[index] != amalgamated[index]),
        limit,
    )
    print(
        f"amalgamation output differs at byte {position}: "
        f"library length {len(reference)}, amalgamation length {len(amalgamated)}",
        file=sys.stderr,
    )
    print("--- library ---", file=sys.stderr)
    print(reference[max(0, position - 300):position + 300], file=sys.stderr)
    print("--- amalgamation ---", file=sys.stderr)
    print(amalgamated[max(0, position - 300):position + 300], file=sys.stderr)
    raise SystemExit(1)


def compile_and_run(
    compiler: list[str], include_dir: pathlib.Path, isolated: bool, output: pathlib.Path
) -> str:
    source = ROOT / "tests" / "amalgamation_smoke.c"
    command = [
        *compiler,
        "-std=c99",
        "-Wall",
        "-Wextra",
        "-Wpedantic",
        "-Wstrict-prototypes",
        "-Werror",
        f"-I{include_dir}",
        str(source),
    ]
    if isolated:
        command.append("-DVEDUTA_IMPLEMENTATION")
    else:
        command.extend(
            [
                str(ROOT / "src" / "veduta.c"),
                str(ROOT / "src" / "veduta_glsl.c"),
            ]
        )
    command.extend(["-o", str(output)])
    if not sys.platform.startswith("win"):
        command.append("-lm")
    result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
    if result.returncode != 0:
        print("compile command: " + shlex.join(command), file=sys.stderr)
        if result.stdout:
            print(result.stdout, file=sys.stderr)
        if result.stderr:
            print(result.stderr, file=sys.stderr)
        raise SystemExit(1)
    return run_executable(output)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library-exe", type=pathlib.Path)
    parser.add_argument("--amalgamation-exe", type=pathlib.Path)
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="only check that the generated single header is current",
    )
    args = parser.parse_args()

    check_generated()
    if args.check_only:
        return 0
    if (args.library_exe is None) != (args.amalgamation_exe is None):
        parser.error("--library-exe and --amalgamation-exe must be given together")
    if args.library_exe is not None:
        compare_outputs(
            run_executable(args.library_exe),
            run_executable(args.amalgamation_exe),
        )
        return 0

    single_include = ROOT / "single_include"
    if not (single_include / "veduta.h").is_file():
        raise SystemExit("single_include/veduta.h is missing")
    compiler = compiler_command()
    with tempfile.TemporaryDirectory(prefix="veduta-amalgamation-") as temp:
        temp_dir = pathlib.Path(temp)
        isolated = temp_dir / "include"
        isolated.mkdir()
        shutil.copyfile(single_include / "veduta.h", isolated / "veduta.h")
        reference = compile_and_run(
            compiler, ROOT / "include", False, temp_dir / "reference"
        )
        amalgamated = compile_and_run(
            compiler, isolated, True, temp_dir / "amalgamated"
        )
        compare_outputs(reference, amalgamated)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
