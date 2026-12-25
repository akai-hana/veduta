#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Install Veduta and smoke-test CMake and pkg-config consumers.
set -eu

if [ "$#" -lt 1 ]; then
    echo "usage: $0 /path/to/build" >&2
    exit 2
fi

build_dir=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
tmp_dir=$(mktemp -d)
trap 'rm -rf "$tmp_dir"' EXIT HUP INT TERM
prefix="$tmp_dir/install"
src="$tmp_dir/src"

cmake --install "$build_dir" --prefix "$prefix" >/dev/null
if [ ! -f "$prefix/share/man/man3/veduta.3" ]; then
    echo "installed veduta.3 manpage not found" >&2
    exit 1
fi
mkdir -p "$src"

cat > "$src/main.c" <<'EOF'
#include <stdio.h>
#include <veduta.h>

int main(void)
{
    vd_projector projector = vd_projector_auto(90.0f, 16.0f / 9.0f);
    float ray[3];
    if (vd_screen_to_ray(&projector, 0.0f, 0.0f, ray) != VD_OK) return 1;
    printf("%s\n", vd_projection_info_get(projector.projection_a)->name);
    return 0;
}
EOF

# CMake package consumer.
mkdir -p "$src/cmake"
cp "$src/main.c" "$src/cmake/main.c"
cat > "$src/cmake/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.16)
project(veduta_consumer C)
find_package(veduta CONFIG REQUIRED)
add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE veduta::veduta)
EOF
cmake -S "$src/cmake" -B "$tmp_dir/build-cmake" \
    -DCMAKE_PREFIX_PATH="$prefix" >/dev/null
cmake --build "$tmp_dir/build-cmake" --parallel >/dev/null
consumer=$(find "$tmp_dir/build-cmake" -type f -name consumer -perm -u+x | head -n 1)
if [ -z "$consumer" ] || [ "$("$consumer")" != "rectilinear" ]; then
    echo "CMake consumer failed" >&2
    exit 1
fi

# pkg-config static consumer.
if command -v pkg-config >/dev/null 2>&1; then
    pc_file=$(find "$prefix" -type f -name veduta.pc | head -n 1)
    if [ -z "$pc_file" ]; then
        echo "installed veduta.pc not found" >&2
        exit 1
    fi
    pc_dir=$(dirname "$pc_file")
    version=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --modversion veduta)
    expected=$(sed -n \
        -e 's/^#define VD_VERSION_MAJOR \([0-9]*\)/\1/p' \
        -e 's/^#define VD_VERSION_MINOR \([0-9]*\)/\1/p' \
        -e 's/^#define VD_VERSION_PATCH \([0-9]*\)/\1/p' \
        "$root/include/veduta.h" | paste -sd. -)
    if [ "$version" != "$expected" ]; then
        echo "pkg-config version $version != header version $expected" >&2
        exit 1
    fi
    cflags=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --cflags veduta)
    libs=$(PKG_CONFIG_PATH="$pc_dir" pkg-config --libs --static veduta)
    # Intentional word splitting of compiler flags.
    cc $cflags "$src/main.c" -o "$tmp_dir/consumer-pkg" $libs
    if [ "$("$tmp_dir/consumer-pkg")" != "rectilinear" ]; then
        echo "pkg-config consumer failed" >&2
        exit 1
    fi
else
    echo "pkg-config not found; skipped pkg-config consumer" >&2
fi

echo "installed package consumers passed"
