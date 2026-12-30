#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Validate the checked-in GLSL 330 snippets with glslangValidator."""

from __future__ import annotations

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
GLSL = ROOT / "glsl"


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


def ray_source() -> str:
    return (
        (GLSL / "veduta_defs.glsl").read_text(encoding="utf-8")
        + "\n"
        + (GLSL / "veduta_ray.glsl").read_text(encoding="utf-8")
    )


def direct_source() -> str:
    return (GLSL / "veduta_direct.glsl").read_text(encoding="utf-8")


def main() -> int:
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

    ray = ray_source()
    direct = direct_source()
    fragment = (
        "#version 330 core\n"
        + ray
        + "\n"
        + "uniform vec2 uNdc;\n"
        + "uniform float uAspect;\n"
        + "uniform float uScaleA;\n"
        + "uniform float uScaleB;\n"
        + "uniform ivec2 uProj;\n"
        + "uniform float uBlend;\n"
        + "out vec4 fragColor;\n"
        + "void main() {\n"
        + "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        + "        uAspect, uScaleA, uScaleB, uProj.x, uProj.y, uBlend);\n"
        + "    vec3 ray = vd_screen_to_ray(uNdc, u);\n"
        + "    float clip_z = 0.0, ndc_z = 0.0;\n"
        + "    bool depth_ok =\n"
        + "        vd_depth_to_clip_z(VD_DEPTH_RANGE_OPENGL,\n"
        + "                           1.0, 0.1, 100.0, clip_z) &&\n"
        + "        vd_depth_to_ndc_z(VD_DEPTH_RANGE_ZERO_TO_ONE,\n"
        + "                          1.0, 0.1, 100.0, ndc_z);\n"
        + "    fragColor = vec4(ray + vec3(clip_z, ndc_z,\n"
        + "                                depth_ok ? 0.0 : 1.0), 1.0);\n"
        + "}\n"
    )
    vertex = (
        "#version 330 core\n"
        + ray
        + "\n"
        + direct
        + "\n"
        + "uniform vec3 uViewPos;\n"
        + "uniform float uAspect;\n"
        + "uniform float uScaleA;\n"
        + "uniform float uScaleB;\n"
        + "uniform ivec2 uProj;\n"
        + "uniform float uBlend;\n"
        + "uniform float uNear;\n"
        + "uniform float uFar;\n"
        + "void main() {\n"
        + "    vdProjectorUniforms u = vdProjectorUniforms(\n"
        + "        uAspect, uScaleA, uScaleB, uProj.x, uProj.y, uBlend);\n"
        + "    vec3 dir = vec3(0.0, 0.0, -1.0);\n"
        + "    vec2 ndc = vd_forward_ndc(dir, u);\n"
        + "    gl_Position = vd_direct_clip_range(\n"
        + "        vec3(ndc, -1.0), u, uNear, uFar,\n"
        + "        VD_DEPTH_RANGE_ZERO_TO_ONE);\n"
        + "}\n"
    )

    with tempfile.TemporaryDirectory(prefix="veduta-glsl-") as tmp:
        tmp_dir = pathlib.Path(tmp)
        shaders = (
            ("veduta_ray.frag", fragment),
            ("veduta_direct.vert", vertex),
        )
        for name, source in shaders:
            shader = tmp_dir / name
            shader.write_text(source, encoding="utf-8")
            subprocess.run([validator, str(shader)], check=True)
    print("GLSL snippets validated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
