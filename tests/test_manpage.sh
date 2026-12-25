#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Validate the installed manual page with mandoc or groff when available.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
manpage="$root/man/veduta.3"

if [ ! -f "$manpage" ]; then
    echo "missing manpage: $manpage" >&2
    exit 1
fi

if command -v mandoc >/dev/null 2>&1; then
    mandoc -T lint -W error "$manpage"
elif command -v groff >/dev/null 2>&1; then
    groff -mdoc -z -ww "$manpage"
else
    echo "mandoc/groff not found; skipped manpage validation" >&2
fi
