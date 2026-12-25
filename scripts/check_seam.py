#!/usr/bin/env python3
"""Check that no graphics API is used outside its backend, that the toolkit
stays on its own, and that nothing needs the editor or what hosts the engine.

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
            "sys/null/null_gl.cpp",             # a driver that draws nothing
            "sys/sdl/sdl_gl.cpp",
        ),
    ),
    "WebGPU": (
        r"\b(wgpu[A-Z]|WGPU)",
        ("renderer/webgpu/", "toolkit/webgpu/", "toolkit/gallery/",
            "editor/webgpu/", "host/webgpu/", "preview/webgpu/",
            "tests/toolkit/pictures.cpp"),
    ),
}

NOT_CODE = re.compile(
    r"""//[^\n]* | /\*.*?\*/ | "(?:\\.|[^"\\\n])*" """, re.DOTALL | re.VERBOSE
)


# The toolkit is for programs without the engine too. What it may include,
# besides the C++ library: itself, and what a graphics API draws on
TOOLKIT = "toolkit/"
TOOLKIT_INCLUDES = re.compile(
    r"""^\s*\#\s*include\s*(?:
        <(?:[a-z_0-9]+|webgpu/\w+\.h|emscripten\.h|stb_\w+\.h)>
        | "(?:\.\./)?(?:webgpu/)?Kit\w*\.h"
        | "\.\./\.\./sys/(?:native_window|sys_toolkit)\.h"
        | "Gallery\w*\.h"
    )""", re.VERBOSE
)


# Modules on top of the engine, and who may include them besides themselves
USERS = {
    "editor": ("tests/editor/",),
    "host": ("editor/", "preview/"),
    "preview": ("editor/",),
}
MODULE_INCLUDE = re.compile(
    rf"""\s*#\s*include\s*"(?:[^"]*/)?({"|".join(USERS)})/"""
)


def module_includes(name, text):
    """Lines that include a module that they have to do without."""
    for number, line in enumerate(text.splitlines(), 1):
        match = MODULE_INCLUDE.match(line)
        if match and not name.startswith(
                (match[1] + "/",) + USERS[match[1]]):
            yield number, line.strip()


def foreign_includes(name, text):
    """Lines of the toolkit that include what it has to do without."""
    if not name.startswith(TOOLKIT):
        return
    for number, line in enumerate(text.splitlines(), 1):
        if re.match(r"\s*#\s*include", line) \
                and not TOOLKIT_INCLUDES.match(line):
            yield number, line.strip()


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
        text = (ROOT / name).read_text(encoding="latin-1")
        code = strip(text)

        for number, line in foreign_includes(name, text):
            print(f"{name}:{number}: not for the toolkit: {line}")
            found += 1

        for number, line in module_includes(name, text):
            print(f"{name}:{number}: not for this module: {line}")
            found += 1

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
