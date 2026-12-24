#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Compile the embedded GLSL snippets with glslangValidator when available.
set -eu

if [ "$#" -lt 1 ]; then
    echo "usage: $0 /path/to/test_veduta" >&2
    exit 2
fi

test_bin=$1
validator=${GLSLANG_VALIDATOR:-}
if [ -z "$validator" ] && command -v glslangValidator >/dev/null 2>&1; then
    validator=$(command -v glslangValidator)
fi
if [ -z "$validator" ]; then
    echo "SKIP: glslangValidator not found; install glslang or set GLSLANG_VALIDATOR" >&2
    exit 0
fi
if [ ! -x "$validator" ]; then
    echo "GLSLANG_VALIDATOR is not executable: $validator" >&2
    exit 1
fi

tmp_dir=$(mktemp -d)
trap 'rm -rf "$tmp_dir"' EXIT HUP INT TERM

"$test_bin" --write-glsl "$tmp_dir"
"$validator" "$tmp_dir/veduta_ray.frag"
"$validator" "$tmp_dir/veduta_direct.vert"
echo "GLSL snippets validated"
