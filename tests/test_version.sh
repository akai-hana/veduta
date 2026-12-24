#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Verify the version is identical in the public header, CMake, and Zig package.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)

header="$root/include/veduta.h"
cmake_file="$root/CMakeLists.txt"
zon_file="$root/build.zig.zon"

major=$(awk '$1 == "#define" && $2 == "VD_VERSION_MAJOR" { print $3; exit }' "$header")
minor=$(awk '$1 == "#define" && $2 == "VD_VERSION_MINOR" { print $3; exit }' "$header")
patch=$(awk '$1 == "#define" && $2 == "VD_VERSION_PATCH" { print $3; exit }' "$header")
header_version="${major}.${minor}.${patch}"

cmake_version=$(sed -n 's/^[[:space:]]*project([^)]*[[:space:]]VERSION[[:space:]]\([0-9][0-9.]*\).*/\1/p' "$cmake_file" | head -n 1)
zon_version=$(sed -n 's/^[[:space:]]*\.version[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "$zon_file" | head -n 1)

if [ -z "$major" ] || [ -z "$minor" ] || [ -z "$patch" ]; then
    echo "version check failed: missing VD_VERSION_* macros in $header" >&2
    exit 1
fi
if [ -z "$cmake_version" ] || [ -z "$zon_version" ]; then
    echo "version check failed: could not read CMake or build.zig.zon version" >&2
    exit 1
fi
if [ "$header_version" != "$cmake_version" ] || [ "$header_version" != "$zon_version" ]; then
    echo "version mismatch: header=$header_version CMake=$cmake_version build.zig.zon=$zon_version" >&2
    exit 1
fi

echo "version consistent: $header_version"
