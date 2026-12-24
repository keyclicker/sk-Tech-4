#!/usr/bin/env python3
"""Compare what the toolkit draws with the pictures in expected/.

    pictures_test.py <sktech4-toolkit-pictures> <sktech4-toolkit>

GPUs and drivers round differently, so a little may differ. After a change
that is meant, write them again and look at them before the commit:

    PICTURES_UPDATE=1 ctest --preset linux-release -R toolkit-pictures

Exits with 77 if there is no GPU, or no numpy and Pillow to compare with.
"""

import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
EXPECTED = HERE / "expected"
SCREENSHOTS = HERE.parent.parent / "scripts/screenshots.py"

SKIPPED = 77
TOLERANCE = ("--max-delta", "6", "--max-percent", "0.2")

# the whole interface: both themes, scales, and what the user is doing
GALLERY = """
size 640 440
areas x0.36(1,0)
picture gallery-dark.png
click dropdown:Quality
key down
picture gallery-dropdown.png
key escape
theme light
scale 1.25
page 1
picture gallery-light.png
scale 2
page 0
key tab
key tab
picture gallery-focus.png
"""


def main():
    pictures, gallery = sys.argv[1:]

    if missing := [name for name in ("numpy", "PIL")
            if not importlib.util.find_spec(name)]:
        print(f"no {' and '.join(missing)}, skipped")
        return SKIPPED

    update = "PICTURES_UPDATE" in os.environ
    with tempfile.TemporaryDirectory() as temporary:
        out = EXPECTED if update else Path(temporary)
        out.mkdir(exist_ok=True)

        for command, script in (
            ((pictures, out), None),
            ((gallery, "--script", "-"), GALLERY),
        ):
            done = subprocess.run(command, cwd=out, input=script, text=True)
            if done.returncode:
                return done.returncode

        return 0 if update else subprocess.run(
            (sys.executable, SCREENSHOTS, "diff", EXPECTED, out, *TOLERANCE),
        ).returncode


if __name__ == "__main__":
    sys.exit(main())
