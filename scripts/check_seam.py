#!/usr/bin/env python3
"""Check that no graphics API is used outside its backend.

Everything but the backends has to work without OpenGL and without WebGPU,
see docs/rendering.md. Comments and strings don't count.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# What belongs to an API, and the paths that may use it
APIS = {
    "OpenGL": (
        r"\b(qgl[A-Z]|GL_[A-Z]|GLimp_|GL(enum|u?int|float|sizei|ubyte)\b)",
        (
            "renderer/gl/",
            "sys/null/null_platform.cpp",       # a driver that draws nothing
            "sys/sdl/sdl_gl.cpp",
            "tools/compilers/renderbump/",      # draws in its own window
        ),
    ),
    "WebGPU": (
        r"\b(wgpu[A-Z]|WGPU)",
        ("renderer/webgpu/",),
    ),
}

NOT_CODE = re.compile(
    r"""//[^\n]* | /\*.*?\*/ | "(?:\\.|[^"\\\n])*" """, re.DOTALL | re.VERBOSE
)


def strip(text):
    """Blank comments and strings, keep the line numbers."""
    return NOT_CODE.sub(lambda match: "\n" * match[0].count("\n"), text)


def main():
    listing = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard",
         "*.cpp", "*.h"],
        cwd=ROOT, capture_output=True, text=True, check=True,
    )
    files = [
        name for name in listing.stdout.splitlines()
        if not name.startswith("external/")
    ]
    if not files:
        sys.exit("no source files found")

    found = 0

    for name in files:
        code = strip((ROOT / name).read_text(encoding="latin-1"))

        for api, (pattern, allowed) in APIS.items():
            if name.startswith(allowed):
                continue

            for number, line in enumerate(code.splitlines(), 1):
                if re.search(pattern, line):
                    print(f"{name}:{number}: {api}: {line.strip()}")
                    found += 1

    print(f"{found} leaks in {len(files)} files")
    sys.exit(found > 0)


if __name__ == "__main__":
    main()
