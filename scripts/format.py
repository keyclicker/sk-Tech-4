#!/usr/bin/env python3
"""Format the C++ sources, or check that they are formatted.

    scripts/format.py [--check] [file...]

Without files it takes every tracked source. Another release of
clang-format breaks lines at other places, so the version is fixed:

    pipx install clang-format==21.1.8
"""

import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

VERSION = "21.1.8"
ROOT = Path(__file__).resolve().parent.parent
CLANG_FORMAT = os.environ.get("CLANG_FORMAT", "clang-format")

# Files for one run of clang-format
BATCH = 16


def check_version():
    try:
        text = subprocess.check_output([CLANG_FORMAT, "--version"], text=True)
    except FileNotFoundError:
        sys.exit(f"{CLANG_FORMAT} not found, it has to be {VERSION}")

    version = re.search(r"\d+\.\d+\.\d+", text)[0]
    if version != VERSION:
        sys.exit(f"{CLANG_FORMAT} is {version}, it has to be {VERSION}")


def tracked_sources():
    # .clang-format-ignore leaves out what is not ours
    files = subprocess.check_output(
        ["git", "ls-files", "*.cpp", "*.h"], cwd=ROOT, text=True
    )
    return [ROOT / name for name in files.splitlines()]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="change nothing")
    parser.add_argument("files", nargs="*", type=Path)
    args = parser.parse_args()

    check_version()

    files = args.files or tracked_sources()
    batches = [files[i : i + BATCH] for i in range(0, len(files), BATCH)]
    mode = ["--dry-run", "--Werror"] if args.check else ["-i"]

    def run(batch):
        return subprocess.run([CLANG_FORMAT, *mode, *batch]).returncode

    with ThreadPoolExecutor(len(os.sched_getaffinity(0))) as pool:
        failed = any(list(pool.map(run, batches)))

    if failed and args.check:
        print("run scripts/format.py", file=sys.stderr)
    sys.exit(failed)


if __name__ == "__main__":
    main()
