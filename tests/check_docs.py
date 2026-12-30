#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Check public-symbol documentation coverage across header and manpage."""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "include" / "veduta.h"
MANPAGE = ROOT / "man" / "veduta.3"
README = ROOT / "README.md"

FUNC_RE = re.compile(r"\bvd_[a-z][a-z0-9_]*\s*\(")
API_RE = re.compile(r"\bVD_API\b")


def main() -> int:
    header_text = HEADER.read_text(encoding="utf-8")
    header_lines = header_text.splitlines()
    man_text = MANPAGE.read_text(encoding="utf-8")
    readme_text = README.read_text(encoding="utf-8")
    errors: list[str] = []

    # Collect declarations by scanning until the terminating semicolon.
    functions: list[tuple[str, int]] = []
    declaration_texts: list[str] = []
    for index, line in enumerate(header_lines):
        if "VD_API" not in line:
            continue
        declaration = line
        cursor = index
        while ";" not in declaration and cursor + 1 < len(header_lines):
            cursor += 1
            declaration += " " + header_lines[cursor]
        match = FUNC_RE.search(declaration)
        if match is None:
            continue
        name = match.group(0)[:-1].strip()
        functions.append((name, index))
        declaration_texts.append(declaration)

        # Require a nearby contract comment before each declaration.
        previous = "\n".join(header_lines[max(0, index - 8):index + 1])
        if "/*" not in previous and "*/" not in previous:
            errors.append(f"header declaration for {name} has no contract comment")

    if len(functions) < 12:
        errors.append(f"unexpectedly few public functions found: {len(functions)}")
    seen: set[str] = set()
    for name, _ in functions:
        if name in seen:
            continue
        seen.add(name)
        if re.search(rf"\b{re.escape(name)}\b", man_text) is None:
            errors.append(f"manpage does not document {name}")

    for symbol in (
        "vd_projection_uniforms",
        "vd_direct_support",
        "VD_DIRECT_NONE",
        "VD_DIRECT_CONSTRAINED",
        "VD_DIRECT_FULL",
        "vd_projector_create",
        "vd_projector_auto",
        "vd_projector_validate",
        "vd_projector_uniforms",
        "vd_projector_direct_support",
        "vd_screen_to_ray_checked",
        "vd_project_direction_checked",
        "vd_project_clip_checked",
        "vd_project_clip_range",
        "vd_project_clip_range_checked",
        "vd_depth_to_clip_z",
        "vd_depth_to_ndc_z",
        "vd_depth_range",
        "vd_direct_clip_range",
        "VD_DEPTH_OPENGL",
        "VD_DEPTH_ZERO_TO_ONE",
        "vdProjectorUniforms",
    ):
        if symbol not in header_text:
            errors.append(f"header missing new public symbol {symbol}")
        if symbol not in man_text:
            errors.append(f"manpage missing new public symbol {symbol}")

    if "veduta(3)" not in readme_text:
        errors.append("README does not link to the veduta(3) manpage")
    if "vd_screen_to_ray" not in readme_text:
        errors.append("README lacks a minimal C usage example")
    if "vd_glsl_ray" not in readme_text:
        errors.append("README lacks a minimal GLSL usage example")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    print(f"documentation coverage verified ({len(seen)} public functions)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
