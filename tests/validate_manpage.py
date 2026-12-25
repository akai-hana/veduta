#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Validate man/veduta.3 with mandoc, groff, or a portable structural check."""

import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGE = ROOT / "man" / "veduta.3"


def main() -> int:
    if not PAGE.is_file():
        print(f"missing manpage: {PAGE}", file=sys.stderr)
        return 1

    mandoc = shutil.which("mandoc")
    if mandoc:
        subprocess.run([mandoc, "-T", "lint", "-W", "error", str(PAGE)], check=True)
        print("manpage linted with mandoc")
        return 0

    groff = shutil.which("groff")
    if groff:
        subprocess.run([groff, "-mdoc", "-z", "-ww", str(PAGE)], check=True)
        print("manpage linted with groff")
        return 0

    text = PAGE.read_text(encoding="utf-8")
    required = {
        "document date": r"^\.Dd\b",
        "title header": r"^\.Dt\s+(?i:veduta)\s+3\b",
        "NAME section": r"^\.Sh\s+NAME\b",
        "SYNOPSIS section": r"^\.Sh\s+SYNOPSIS\b",
        "DESCRIPTION section": r"^\.Sh\s+DESCRIPTION\b",
    }
    missing = [
        label
        for label, pattern in required.items()
        if re.search(pattern, text, re.M) is None
    ]
    if missing:
        print(
            "manpage structural check failed: missing " + ", ".join(missing),
            file=sys.stderr,
        )
        return 1
    print("manpage structural check passed (mandoc/groff unavailable)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
