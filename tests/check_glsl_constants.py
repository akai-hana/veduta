#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Check shared C/GLSL constants against the single manifest."""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFINE_RE = re.compile(
    r"^\s*#\s*define\s+([A-Z][A-Z0-9_]*)\s+(.+?)\s*$", re.M
)


def parse_defines(path: pathlib.Path) -> dict[str, str]:
    return {
        match.group(1): match.group(2).strip()
        for match in DEFINE_RE.finditer(path.read_text(encoding="utf-8"))
    }


def main() -> int:
    errors: list[str] = []
    manifest_path = ROOT / "include" / "veduta_defs.inc"
    glsl_defs_path = ROOT / "glsl" / "veduta_defs.glsl"
    header = (ROOT / "include" / "veduta.h").read_text(encoding="utf-8")
    manifest = parse_defines(manifest_path)
    glsl_defs = parse_defines(glsl_defs_path)

    if '#include "veduta_defs.inc"' not in header:
        errors.append("include/veduta.h does not include veduta_defs.inc")
    if not manifest:
        errors.append("no constants found in include/veduta_defs.inc")
    for name, value in manifest.items():
        if name not in glsl_defs:
            errors.append(f"GLSL definitions missing {name}")
        elif glsl_defs[name] != value:
            errors.append(
                f"{name}: manifest={value!r} GLSL={glsl_defs[name]!r}"
            )
    for name in sorted(set(glsl_defs) - set(manifest)):
        errors.append(f"GLSL definitions has extra constant {name}")

    # The checked-in generated C file must contain the exact generated GLSL
    # definitions; tools/embed_glsl.py --check verifies byte-level sync too.
    glsl_ray = (ROOT / "glsl" / "veduta_ray.glsl").read_text(encoding="utf-8")
    glsl_direct = (ROOT / "glsl" / "veduta_direct.glsl").read_text(encoding="utf-8")
    combined = glsl_ray + "\n" + glsl_direct
    referenced = {
        name for name in manifest if re.search(rf"\b{re.escape(name)}\b", combined)
    }
    for required in (
        "VD_PROJ_RECTILINEAR",
        "VD_PROJ_PANINI",
        "VD_PROJ_STEREOGRAPHIC",
        "VD_PROJ_MERCATOR",
        "VD_PROJ_EQUIRECTANGULAR",
        "VD_MIN_ASPECT",
        "VD_MAX_ASPECT",
        "VD_MIN_HFOV_DEG",
        "VD_MAX_HFOV_DEG",
        "VD_INTERNAL_MIN_SCALE",
        "VD_INTERNAL_SCALE_REL_TOL",
        "VD_INTERNAL_SCALE_ABS_TOL",
    ):
        if required not in referenced:
            errors.append(f"GLSL snippets do not reference shared constant {required}")

    c_source = (ROOT / "src" / "veduta.c").read_text(encoding="utf-8")
    for required in (
        "VD_INTERNAL_DIRECT_GRID_STEPS",
        "VD_INTERNAL_DIRECT_MIN_FORWARD_Z",
        "VD_INTERNAL_DIRECT_ROUNDTRIP_TOL",
        "VD_INTERNAL_BLEND_NEWTON_EPS",
        "VD_INTERNAL_BLEND_MAX_ITERATIONS",
        "VD_INTERNAL_BLEND_BREAK_RESIDUAL",
        "VD_INTERNAL_BLEND_FINAL_RESIDUAL",
        "VD_INTERNAL_BLEND_DET_MIN",
        "VD_INTERNAL_PI",
        "VD_INTERNAL_HALF_PI",
    ):
        if not re.search(rf"\b{re.escape(required)}\b", c_source):
            errors.append(f"C implementation does not reference shared constant {required}")

    # GLSL must not silently hard-code the old direct-grid limits or bounds.
    for stale in ("0.001", "1000.0", "5.0", "3.14159"):
        if stale in glsl_ray or stale in glsl_direct:
            errors.append(f"GLSL snippets contain hard-coded constant {stale!r}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    print(
        f"shared constants verified across manifest, C header, and GLSL ({len(manifest)} constants)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
