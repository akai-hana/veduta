#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Install Veduta and smoke-test relocated CMake and pkg-config consumers."""

from __future__ import annotations

import argparse
import os
import pathlib
import shlex
import shutil
import subprocess
import sys
import tempfile
import textwrap

from check_version import header_version

ROOT = pathlib.Path(__file__).resolve().parent.parent

MAIN_C = textwrap.dedent(
    """\
    #include <stdio.h>
    #include <veduta.h>

    int main(void)
    {
        vd_projector projector = vd_projector_auto(90.0f, 16.0f / 9.0f);
        if (vd_projector_validate(&projector) != VD_OK) return 1;
        vd_projection_uniforms u;
        if (vd_projector_uniforms(&projector, &u) != VD_OK) return 1;
        if (vd_projector_direct_support(&projector) != VD_DIRECT_FULL) return 1;
        float ray[3];
        if (vd_screen_to_ray(&projector, 0.0f, 0.0f, ray) != VD_OK) return 1;
        const char *glsl = (vd_glsl_ray() != NULL && vd_glsl_direct() != NULL)
            ? "glsl" : "cpu";
        printf("%s %s\\n", vd_projection_info_get(projector.projection_a)->name, glsl);
        return 0;
    }
    """
)

CONSUMER_CMAKE = textwrap.dedent(
    """\
    cmake_minimum_required(VERSION 3.16)
    project(veduta_consumer C)
    find_package(veduta CONFIG REQUIRED)
    add_executable(consumer main.c)
    target_link_libraries(consumer PRIVATE veduta::veduta)
    """
)


def run(
    command: list[str],
    *,
    env: dict[str, str] | None = None,
    expect_output: bool = True,
) -> str:
    result = subprocess.run(
        command, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
    )
    if result.returncode != 0:
        print(result.stdout, file=sys.stderr)
        raise subprocess.CalledProcessError(result.returncode, command)
    return result.stdout if expect_output else ""


def default_config(build_dir: pathlib.Path) -> str:
    cache = build_dir / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("CMAKE_BUILD_TYPE:"):
                value = line.split("=", 1)[1].strip()
                if value:
                    return value
    return "Release"


def find_run_executable(directory: pathlib.Path, name: str) -> pathlib.Path:
    names = [name, name + ".exe"]
    for path in directory.rglob("*"):
        if path.is_file() and path.name in names:
            return path
    raise RuntimeError(f"built executable not found: {name}")


def runtime_env(prefix: pathlib.Path) -> dict[str, str]:
    env = os.environ.copy()
    paths = [
        prefix / "lib",
        prefix / "lib64",
        prefix / "bin",
    ]
    existing = env.get("PATH", "")
    env["PATH"] = os.pathsep.join([*(str(p) for p in paths), existing])
    for variable in ("LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH"):
        old = env.get(variable, "")
        env[variable] = os.pathsep.join(
            [*(str(p) for p in paths), old]
        ).rstrip(os.pathsep)
    return env


def shared_library_present(installed: list[pathlib.Path]) -> bool:
    for path in installed:
        name = path.name
        if (
            name.startswith("libveduta.so")
            or name.startswith("libveduta.dylib")
            or name.startswith("veduta.dll")
            or name.startswith("libveduta.dll")
        ):
            return True
    return False


def static_library_present(installed: list[pathlib.Path]) -> bool:
    return any(
        path.name in ("veduta.lib", "libveduta.a", "libveduta.lib")
        for path in installed
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", help="configured and built CMake directory")
    parser.add_argument("--config", help="multi-config configuration (default: auto)")
    parser.add_argument("--glsl", choices=("ON", "OFF"), required=True)
    parser.add_argument("--shared", choices=("ON", "OFF"), required=True)
    parser.add_argument(
        "--amalgamation",
        choices=("ON", "OFF"),
        default="OFF",
        help="expect the single-header amalgamation install (default: OFF)",
    )
    args = parser.parse_args()

    build_dir = pathlib.Path(args.build_dir).resolve()
    config = args.config or default_config(build_dir)
    glsl_enabled = args.glsl == "ON"
    shared_enabled = args.shared == "ON"
    amalgamation_enabled = args.amalgamation == "ON"
    expected_output = "rectilinear glsl" if glsl_enabled else "rectilinear cpu"

    with tempfile.TemporaryDirectory(prefix="veduta-install-") as tmp:
        scratch = pathlib.Path(tmp)
        original_prefix = scratch / "install-original"
        prefix = scratch / "relocated-install"
        source = scratch / "src"

        run(
            [
                "cmake",
                "--install",
                str(build_dir),
                "--prefix",
                str(original_prefix),
                "--config",
                config,
            ]
        )

        required_names = {
            "veduta.h": None,
            "veduta.3": None,
            "vedutaConfig.cmake": None,
            "veduta.pc": None,
        }
        if not amalgamation_enabled:
            required_names["veduta_defs.inc"] = None
        installed = [p for p in original_prefix.rglob("*") if p.is_file()]
        for path in installed:
            if path.name in required_names:
                required_names[path.name] = path
        missing = [name for name, path in required_names.items() if path is None]
        if missing:
            print(
                "installed files missing: " + ", ".join(sorted(missing)),
                file=sys.stderr,
            )
            return 1
        expected_header = (
            ROOT / "single_include" / "veduta.h"
            if amalgamation_enabled
            else ROOT / "include" / "veduta.h"
        )
        if required_names["veduta.h"].read_bytes() != expected_header.read_bytes():
            print("installed veduta.h does not match expected source", file=sys.stderr)
            return 1
        if amalgamation_enabled and any(
            path.name == "veduta_defs.inc" for path in installed
        ):
            print(
                "split header veduta_defs.inc installed in amalgamation mode",
                file=sys.stderr,
            )
            return 1
        for name in ("veduta_defs.glsl", "veduta_ray.glsl", "veduta_direct.glsl"):
            installed_glsl = original_prefix / "share" / "veduta" / "glsl" / name
            expected_glsl = ROOT / "glsl" / name
            if not installed_glsl.is_file():
                print(f"installed GLSL source missing: {name}", file=sys.stderr)
                return 1
            if installed_glsl.read_bytes() != expected_glsl.read_bytes():
                print(f"installed GLSL source differs: {name}", file=sys.stderr)
                return 1
        if shared_enabled:
            if not shared_library_present(installed):
                print("installed shared library missing", file=sys.stderr)
                return 1
        elif not static_library_present(installed):
            print("installed static library missing", file=sys.stderr)
            return 1

        # Relocate the install tree before consuming it to verify relocation.
        shutil.move(str(original_prefix), str(prefix))
        if original_prefix.exists():
            print("relocation left original install tree behind", file=sys.stderr)
            return 1

        source.mkdir()
        (source / "main.c").write_text(MAIN_C, encoding="utf-8")
        cmake_dir = source / "cmake"
        cmake_dir.mkdir()
        (cmake_dir / "main.c").write_text(MAIN_C, encoding="utf-8")
        (cmake_dir / "CMakeLists.txt").write_text(CONSUMER_CMAKE, encoding="utf-8")

        cmake_build = scratch / "build-cmake"
        consumer_prefix = os.pathsep.join(
            [str(prefix), os.environ.get("CMAKE_PREFIX_PATH", "")]
        ).rstrip(os.pathsep)
        run(
            [
                "cmake",
                "-S",
                str(cmake_dir),
                "-B",
                str(cmake_build),
                f"-DCMAKE_PREFIX_PATH={consumer_prefix}",
                f"-DCMAKE_BUILD_TYPE={config}",
            ]
        )
        run(["cmake", "--build", str(cmake_build), "--config", config, "--parallel"])
        consumer = find_run_executable(cmake_build, "consumer")
        output = run([str(consumer)], env=runtime_env(prefix)).strip()
        if output != expected_output:
            print(
                f"CMake consumer printed {output!r}, expected {expected_output!r}",
                file=sys.stderr,
            )
            return 1

        example_source = scratch / "example-consumer"
        shutil.copytree(ROOT / "examples" / "consumer", example_source)
        example_build = scratch / "build-example-consumer"
        run(
            [
                "cmake",
                "-S",
                str(example_source),
                "-B",
                str(example_build),
                f"-DCMAKE_PREFIX_PATH={consumer_prefix}",
                f"-DCMAKE_BUILD_TYPE={config}",
            ]
        )
        run(["cmake", "--build", str(example_build), "--config", config, "--parallel"])
        example_consumer = find_run_executable(example_build, "consumer")
        example_output = run(
            [str(example_consumer)], env=runtime_env(prefix)
        ).strip()
        if not example_output.startswith("rectilinear ray="):
            print(
                f"example consumer printed {example_output!r}",
                file=sys.stderr,
            )
            return 1

        pc_file = required_names["veduta.pc"]
        relocated_pc = prefix / pc_file.relative_to(original_prefix)
        pkg_config = shutil.which("pkg-config") or shutil.which("pkgconf")
        if pkg_config is None:
            print("pkg-config not found; skipped pkg-config consumer")
        else:
            env = runtime_env(prefix)
            existing = env.get("PKG_CONFIG_PATH", "")
            env["PKG_CONFIG_PATH"] = (
                str(relocated_pc.parent)
                + (os.pathsep + existing if existing else "")
            )
            version = run([pkg_config, "--modversion", "veduta"], env=env).strip()
            expected = header_version()
            if version != expected:
                print(
                    f"pkg-config version {version} != header version {expected}",
                    file=sys.stderr,
                )
                return 1

            cflags = shlex.split(
                run([pkg_config, "--cflags", "veduta"], env=env),
                posix=(os.name != "nt"),
            )
            libs_args = ["--libs"]
            if not shared_enabled:
                libs_args.append("--static")
            libs_args.append("veduta")
            libs = shlex.split(
                run([pkg_config, *libs_args], env=env),
                posix=(os.name != "nt"),
            )
            if shared_enabled and any("VD_SHARED" in flag for flag in cflags) is False:
                print(
                    "pkg-config shared Cflags missing -DVD_SHARED",
                    file=sys.stderr,
                )
                return 1
            if os.name == "nt" and any(
                path.name in ("veduta.lib", "libveduta.lib") for path in installed
            ):
                # A pkg-config library built with MSVC is ABI-incompatible with
                # a MinGW cc found on PATH. The CMake consumer above already
                # linked and ran with the matching toolchain.
                print("pkg-config metadata verified; MSVC link consumer skipped")
            else:
                compiler = (
                    os.environ.get("CC")
                    or shutil.which("cc")
                    or shutil.which("gcc")
                    or shutil.which("clang")
                )
                if compiler is None:
                    print("pkg-config metadata verified; no C compiler for consumer")
                else:
                    executable = scratch / (
                        "consumer-pkg" + (".exe" if os.name == "nt" else "")
                    )
                    run(
                        [
                            compiler,
                            *cflags,
                            str(source / "main.c"),
                            "-o",
                            str(executable),
                            *libs,
                        ]
                    )
                    output = run([str(executable)], env=env).strip()
                    if output != expected_output:
                        print(
                            f"pkg-config consumer printed {output!r}, "
                            f"expected {expected_output!r}",
                            file=sys.stderr,
                        )
                        return 1

    mode = "shared" if shared_enabled else "static"
    glsl = "GLSL" if glsl_enabled else "CPU-only"
    print(f"installed package consumers passed ({mode}, {glsl})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
