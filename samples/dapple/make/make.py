#!/usr/bin/env python3
"""Make the content of Dapple: everything in dapple/ that isn't text.

    samples/dapple/make/make.py              all of it
    samples/dapple/make/make.py levels defs  some of it

The levels have to be compiled after that, see the README.
"""

import sys
from pathlib import Path

import defs
import font
import levels
import models
import sounds
import textures

CONTENT = Path(__file__).resolve().parent.parent / "dapple"

STEPS = {
    "defs": lambda: defs.write(CONTENT / "def"),
    "font": lambda: font.write(CONTENT / "fonts"),
    "levels": lambda: levels.write(CONTENT / "maps"),
    "models": lambda: models.write(CONTENT / "models" / "dapple"),
    "sounds": lambda: sounds.write(CONTENT / "sound" / "dapple"),
    "textures": lambda: textures.write(CONTENT / "textures" / "dapple"),
}


def main():
    names = sys.argv[1:] or list(STEPS)
    for name in names:
        if name not in STEPS:
            sys.exit(f"no such step: {name}. There are {', '.join(STEPS)}")
        STEPS[name]()


if __name__ == "__main__":
    main()
