#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Validate the checked-in GLSL snippets across supported GLSL targets."""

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


def fragment_source(version: str, vulkan: bool) -> str:
    if vulkan:
        declarations = (
            "layout(set=0, binding=0) uniform Params {\n"
            "    vec2 uNdc;\n"
            "    float uAspect;\n"
            "    float uScaleA;\n"
            "    float uScaleB;\n"
            "    ivec2 uProj;\n"
            "    float uBlend;\n"
            "};\n"
            "layout(location=0) out vec4 fragColor;\n"
        )
    else:
        declarations = (
            "uniform vec2 uNdc;\n"
            "uniform float uAspect;\n"
            "uniform float uScaleA;\n"
            "uniform float uScaleB;\n"
            "uniform ivec2 uProj;\n"
            "uniform float uBlend;\n"
            "out vec4 fragColor;\n"
        )
    return (
        version
        + ray_source()
        + "\n"
        + declarations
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


def vertex_source(version: str, vulkan: bool) -> str:
    if vulkan:
        declarations = (
            "layout(set=0, binding=0) uniform Params {\n"
            "    vec3 uViewPos;\n"
            "    float uAspect;\n"
            "    float uScaleA;\n"
            "    float uScaleB;\n"
            "    ivec2 uProj;\n"
            "    float uBlend;\n"
            "    float uNear;\n"
            "    float uFar;\n"
            "};\n"
        )
    else:
        declarations = (
            "uniform vec3 uViewPos;\n"
            "uniform float uAspect;\n"
            "uniform float uScaleA;\n"
            "uniform float uScaleB;\n"
            "uniform ivec2 uProj;\n"
            "uniform float uBlend;\n"
            "uniform float uNear;\n"
            "uniform float uFar;\n"
        )
    return (
        version
        + ray_source()
        + "\n"
        + direct_source()
        + "\n"
        + declarations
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

    targets = (
        ("GLSL 330 core", "#version 330 core\n", None),
        ("GLSL ES 300", "#version 300 es\n", None),
        ("GLSL 450 core", "#version 450 core\n", None),
        ("GLSL 450 Vulkan", "#version 450\n", "vulkan1.0"),
    )
    validated = 0
    with tempfile.TemporaryDirectory(prefix="veduta-glsl-") as tmp:
        tmp_dir = pathlib.Path(tmp)
        for label, version, vulkan_env in targets:
            vulkan = vulkan_env is not None
            shaders = (
                ("veduta_ray.frag", fragment_source(version, vulkan)),
                ("veduta_direct.vert", vertex_source(version, vulkan)),
            )
            for name, source in shaders:
                shader = tmp_dir / name
                shader.write_text(source, encoding="utf-8")
                command = [validator]
                if vulkan:
                    command += [
                        "-V",
                        "--target-env",
                        vulkan_env,
                        "-o",
                        str(tmp_dir / f"{name}.spv"),
                    ]
                command.append(str(shader))
                result = subprocess.run(command, capture_output=True, text=True)
                if result.returncode != 0:
                    print(
                        f"GLSL validation failed for {label} ({name}):",
                        file=sys.stderr,
                    )
                    print(result.stdout, file=sys.stderr)
                    print(result.stderr, file=sys.stderr)
                    return 1
                validated += 1
    print(f"GLSL snippets validated for {len(targets)} targets ({validated} shaders)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
