#!/usr/bin/env python3
"""Check the C++ sources with clang-tidy, .clang-tidy has the list.

    cmake --preset linux-asan
    scripts/tidy.py [--fix] [--build <dir>] [pattern...]

Without patterns it takes every source of the build, with them those that
match one, like `game/ai`. The game is checked as `base` and as `d3xp`.
What passed is remembered by its preprocessed text, so a second run looks
only at what changed. Run scripts/format.py after --fix.
"""

import argparse
import hashlib
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

VERSION = "21"
ROOT = Path(__file__).resolve().parent.parent
CLANG_TIDY = os.environ.get("CLANG_TIDY", "clang-tidy")
CLANG = os.environ.get("CLANG", "clang++")
CACHE = Path(os.environ.get("TIDY_CACHE_DIR", ROOT / "build/tidy-cache"))

# The build may be configured for GCC, which has warnings of its own
IGNORE_GCC = "-Wno-unknown-warning-option"


def check_version():
    text = subprocess.check_output([CLANG_TIDY, "--version"], text=True)
    if not re.search(rf"version {VERSION}\.", text):
        sys.exit(f"{CLANG_TIDY} has to be version {VERSION}")


def commands(build, patterns):
    """One compile command for a source, more if it is built differently."""
    found = {}

    for entry in json.loads((build / "compile_commands.json").read_text()):
        file = Path(entry["file"])
        if not file.is_relative_to(ROOT) or file.is_relative_to(build):
            continue

        name = str(file.relative_to(ROOT))
        if name.startswith("external/") or file.suffix == ".c":
            continue
        if patterns and not any(re.search(p, name) for p in patterns):
            continue

        variant = ""
        if "/d3xp.dir/" in entry["command"]:
            variant = "d3xp"
        elif "-DID_DEDICATED" in entry["command"]:
            variant = "ded" if "ID_DEDICATED" in file.read_text() else ""
        found.setdefault((name, variant), entry)

    return [entry for _, entry in sorted(found.items())]


def check_patterns(entries, patterns):
    """A file that the build doesn't know would pass without a look at it."""
    names = [str(Path(entry["file"]).relative_to(ROOT)) for entry in entries]
    unknown = [p for p in patterns if not any(re.search(p, n) for n in names)]
    if unknown:
        sys.exit("not in the build, configure it again: " + " ".join(unknown))


def digest(entry):
    """The text the compiler sees, with comments: NOLINT is one."""
    args = shlex.split(entry["command"])
    del args[args.index("-o") : args.index("-o") + 2]
    args = [arg for arg in args if arg != "-c" and Path(arg).name != "ccache"]

    text = subprocess.check_output(
        [CLANG, *args[1:], IGNORE_GCC, "-E", "-C", "-P"], cwd=entry["directory"]
    )
    config = (ROOT / ".clang-tidy").read_bytes()

    return hashlib.sha256(config + shlex.join(args).encode() + text).hexdigest()


def tidy(entry, fix):
    """What clang-tidy has to say, or nothing."""
    passed = CACHE / digest(entry)
    if passed.exists():
        return ""

    # A database with one entry, or a file of three targets runs three times
    with tempfile.TemporaryDirectory() as database:
        path = Path(database) / "compile_commands.json"
        path.write_text(json.dumps([entry]))

        command = [CLANG_TIDY, "--quiet", "-p", database, entry["file"]]
        command.append(f"--extra-arg={IGNORE_GCC}")
        if fix:
            command.append("--fix")
        run = subprocess.run(command, capture_output=True, text=True)

    if run.returncode == 0:
        passed.touch()
        return ""
    return run.stdout or run.stderr


def tidy_path(match):
    """`game/../idlib/Str.h` and `ui/../idlib/Str.h` are one file."""
    return os.path.normpath(match[0])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--fix", action="store_true", help="repair the files")
    parser.add_argument("--build", type=Path, default=ROOT / "build/linux-asan")
    parser.add_argument("patterns", nargs="*")
    args = parser.parse_args()

    check_version()
    CACHE.mkdir(parents=True, exist_ok=True)

    # Two fixes of one header at a time would break it
    jobs = 1 if args.fix else len(os.sched_getaffinity(0))
    entries = commands(args.build.resolve(), args.patterns)
    check_patterns(entries, args.patterns)

    seen = set()
    with ThreadPoolExecutor(jobs) as pool:
        for output in pool.map(lambda entry: tidy(entry, args.fix), entries):
            # A header has the same finding in each file that includes it
            for finding in re.split(r"(?m)^(?=/\S+:\d+:\d+: \w+: )", output):
                finding = re.sub(r"^\S+", tidy_path, finding)
                if finding.strip() and finding not in seen:
                    seen.add(finding)
                    print(finding, end="", flush=True)

    sys.exit(bool(seen))


if __name__ == "__main__":
    main()
