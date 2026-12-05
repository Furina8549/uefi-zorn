#!/usr/bin/env python3
"""Apply the zorn menu defaults (10 s countdown, Tools entry preselected) to a
UniXNU checkout.

The built-in menu is compiled from UniXNUPkg/Library/UniXNULib, so an FD built
without a ZORNESP payload carries that menu. Run this against the UniXNU tree
before `./unixnu build firmware`:

    python3 uefi-zorn/scripts/patch-zorn-menu.py --unixnu ./UniXNU

It is idempotent: a second run reports "already applied".
"""
import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "uefi-zorn/patches/unixnu/0001-builtin-menu-ten-second-countdown-default-tools.patch"
MARKS = {
    'package/UniXNUPkg/Library/UniXNULib/Config.c': ['"rotate = 0\\n"', '"default = \\"tools\\"\\n"'],
    'package/UniXNUPkg/Library/UniXNULib/Menu.c': ['fallback_timeout = 0 turns the automatic boot off'],
}

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--unixnu", type=Path, required=True, help="UniXNU checkout to patch")
args = parser.parse_args()
tree = args.unixnu.resolve()
if not (tree / "package/UniXNUPkg/Library/UniXNULib/Config.c").is_file():
    raise SystemExit(f"not a UniXNU checkout: {tree}")

applied = all(m in (tree / f).read_text() for f, ms in MARKS.items() for m in ms)
if applied:
    print("already applied")
    raise SystemExit(0)

result = subprocess.run(["patch", "-p1", "-d", str(tree), "-i", str(PATCH)])
if result.returncode != 0:
    raise SystemExit("patch failed; inspect the rejects in the UniXNU tree")
for path, marks in MARKS.items():
    text = (tree / path).read_text()
    missing = [m for m in marks if m not in text]
    if missing:
        raise SystemExit(f"{path}: missing {missing}")
print("applied")
