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

ROOT = pathlib.Path(__file__).resolve().parent.parent

MAIN_C = textwrap.dedent(
    """\
    #include <stdio.h>
    #include <veduta.h>

    int main(void)
    {
        vd_projector projector = vd_projector_auto(90.0f, 16.0f / 9.0f);
        float ray[3];
        if (vd_screen_to_ray(&projector, 0.0f, 0.0f, ray) != VD_OK) return 1;
        printf("%s\\n", vd_projection_info_get(projector.projection_a)->name);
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


def run(command: list[str], *, env: dict[str, str] | None = None) -> str:
    result = subprocess.run(
        command, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
    )
    if result.returncode != 0:
        print(result.stdout, file=sys.stderr)
        raise subprocess.CalledProcessError(result.returncode, command)
    return result.stdout


def default_config(build_dir: pathlib.Path) -> str:
    cache = build_dir / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("CMAKE_BUILD_TYPE:"):
                value = line.split("=", 1)[1].strip()
                if value:
                    return value
    return "Release"


def header_version() -> str:
    header = (ROOT / "include" / "veduta.h").read_text(encoding="utf-8")
    parts = []
    for component in ("MAJOR", "MINOR", "PATCH"):
        marker = f"#define VD_VERSION_{component} "
        value = None
        for line in header.splitlines():
            fields = line.split()
            if fields[:2] == ["#define", f"VD_VERSION_{component}"]:
                value = fields[2]
                break
        if value is None:
            raise RuntimeError(f"missing VD_VERSION_{component}")
        parts.append(value)
    return ".".join(parts)


def find_run_executable(directory: pathlib.Path, name: str) -> pathlib.Path:
    names = [name, name + ".exe"]
    for path in directory.rglob("*"):
        if path.is_file() and path.name in names:
            return path
    raise RuntimeError(f"built executable not found: {name}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", help="configured and built CMake directory")
    parser.add_argument("--config", help="multi-config configuration (default: auto)")
    args = parser.parse_args()

    build_dir = pathlib.Path(args.build_dir).resolve()
    config = args.config or default_config(build_dir)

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
        library = next(
            (
                path
                for path in installed
                if path.name in ("veduta.lib", "libveduta.a")
            ),
            None,
        )
        if library is None:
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
        output = run([str(consumer)]).strip()
        if output != "rectilinear":
            print(
                f"CMake consumer printed {output!r}, expected 'rectilinear'",
                file=sys.stderr,
            )
            return 1

        pc_file = required_names["veduta.pc"]
        relocated_pc = prefix / pc_file.relative_to(original_prefix)
        pkg_config = shutil.which("pkg-config") or shutil.which("pkgconf")
        if pkg_config is None:
            print("pkg-config not found; skipped pkg-config consumer")
        else:
            env = os.environ.copy()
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
            libs = shlex.split(
                run([pkg_config, "--libs", "--static", "veduta"], env=env),
                posix=(os.name != "nt"),
            )
            if os.name == "nt" and library.name == "veduta.lib":
                # The pkg-config library was built with MSVC; a MinGW `cc`
                # found on PATH is ABI-incompatible. The CMake consumer above
                # already linked and ran against the installed library with
                # the matching toolchain.
                print(
                    "pkg-config metadata verified; MSVC link consumer skipped"
                )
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
                    output = run([str(executable)]).strip()
                    if output != "rectilinear":
                        print(
                            f"pkg-config consumer printed {output!r}, "
                            "expected 'rectilinear'",
                            file=sys.stderr,
                        )
                        return 1

    print("installed package consumers passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
