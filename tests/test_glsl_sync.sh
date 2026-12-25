#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Verify src/veduta_glsl.c matches the canonical GLSL sources.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: python3 not found; cannot verify generated GLSL embedding" >&2
    exit 0
fi

python3 "$root/tools/embed_glsl.py" --check "$root/src/veduta_glsl.c"
