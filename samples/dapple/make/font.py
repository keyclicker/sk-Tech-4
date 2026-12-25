"""The letters, drawn with a round pen, in the font files of the engine.

A letter is a list of strokes on a grid: the base line is 0, small letters are
5 high, capitals 7, tails go down to -2. A stroke is a list of points, a curve
goes through them if it begins with "~".
"""

import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

import textures

BIG = 8
PAGE = Path(__file__).resolve().parent.parent / "page"


def circle(x, y, rx, ry, start=0, end=360, steps=90):
    """Degrees, counter clockwise from the right"""
    return [(x + rx * np.cos(a), y + ry * np.sin(a))
        for a in np.radians(np.linspace(start, end, steps))]


O = circle(2.2, 2.5, 2.2, 2.5)
CIRCLE = circle(3.1, 3.5, 3.1, 3.5)

# width, strokes
GLYPHS = {
    " ": (2.2, []),
    "a": (4.4, [O, [(4.4, 5), (4.4, 0)]]),
    "b": (4.4, [O, [(0, 7.4), (0, 0)]]),
    "c": (3.8, [circle(2.2, 2.5, 2.2, 2.5, 48, 312)]),
    "d": (4.4, [O, [(4.4, 7.4), (4.4, 0)]]),
    "e": (4.4, [[(0.1, 2.6), (4.4, 2.6)]
        + circle(2.2, 2.5, 2.2, 2.5, 3, 318)]),
    "f": (3.0, [circle(2.4, 5.7, 1.4, 1.6, 75, 180) + [(1, 0)],
        [(0, 4.6), (2.5, 4.6)]]),
    "g": (4.4, [O, [(4.4, 5), (4.4, 0)]
        + circle(2.2, -0.2, 2.2, 2.0, 0, -150)]),
    "h": (4.2, [[(0, 7.4), (0, 0)],
        circle(2.1, 2.9, 2.1, 2.1, 180, 0) + [(4.2, 0)]]),
    "i": (0.0, [[(0, 4.9), (0, 0)], [(0, 7.0), (0, 7.02)]]),
    "j": (1.2, [[(1.2, 4.9), (1.2, -0.6)]
        + circle(0, -0.7, 1.2, 1.4, 0, -90), [(1.2, 7), (1.2, 7.02)]]),
    "k": (3.6, [[(0, 7.4), (0, 0)], [(3.4, 4.8), (0.1, 1.9)],
        [(1.4, 2.9), (3.6, 0)]]),
    "l": (0.9, [[(0, 7.4), (0, 1)] + circle(0.9, 1, 0.9, 1, 180, 270)]),
    "m": (6.8, [[(0, 5), (0, 0)],
        circle(1.7, 3.3, 1.7, 1.7, 180, 0) + [(3.4, 0)],
        circle(5.1, 3.3, 1.7, 1.7, 180, 0) + [(6.8, 0)]]),
    "n": (4.2, [[(0, 5), (0, 0)],
        circle(2.1, 2.9, 2.1, 2.1, 180, 0) + [(4.2, 0)]]),
    "o": (4.4, [O]),
    "p": (4.4, [O, [(0, 5), (0, -2.2)]]),
    "q": (4.4, [O, [(4.4, 5), (4.4, -2.2)]]),
    "r": (2.6, [[(0, 5), (0, 0)], circle(2.1, 2.9, 2.1, 2.1, 180, 70)]),
    "s": (3.4, [circle(1.75, 3.75, 1.5, 1.25, 40, 270)
        + circle(1.7, 1.25, 1.65, 1.25, 90, -140)]),
    "t": (2.6, [[(0.9, 6.8), (0.9, 1.3)]
        + circle(2.2, 1.3, 1.3, 1.3, 180, 275), [(0, 4.8), (2.5, 4.8)]]),
    "u": (4.2, [[(0, 5), (0, 2.1)] + circle(2.1, 2.1, 2.1, 2.1, 180, 360)
        + [(4.2, 5)], [(4.2, 2), (4.2, 0)]]),
    "v": (4.2, [[(0, 5), (2.1, 0), (4.2, 5)]]),
    "w": (6.4, [[(0, 5), (1.6, 0), (3.2, 4.6), (4.8, 0), (6.4, 5)]]),
    "x": (3.8, [[(0, 5), (3.8, 0)], [(3.8, 5), (0, 0)]]),
    "y": (4.2, [[(0, 5), (2.1, 0.1)], [(4.2, 5), (1.3, -2.1)]]),
    "z": (3.6, [[(0, 5), (3.6, 5), (0, 0), (3.7, 0)]]),

    "A": (5.6, [[(0, 0), (2.8, 7), (5.6, 0)], [(1, 2.4), (4.6, 2.4)]]),
    "B": (4.6, [[(0, 3.7), (2.6, 3.7)] + circle(2.7, 5.35, 1.6, 1.65, -90, 90)
        + [(0, 7), (0, 0), (2.7, 0)] + circle(2.8, 1.85, 1.8, 1.85, -90, 90)]),
    "C": (5.4, [circle(3.1, 3.5, 3.1, 3.5, 45, 315)]),
    "D": (5.6, [[(0, 0), (0, 7), (2.2, 7)]
        + circle(2.2, 3.5, 3.4, 3.5, 90, -90) + [(0, 0)]]),
    "E": (4.0, [[(4, 7), (0, 7), (0, 0), (4, 0)], [(0, 3.6), (3.4, 3.6)]]),
    "F": (4.0, [[(4, 7), (0, 7), (0, 0)], [(0, 3.6), (3.4, 3.6)]]),
    "G": (5.8, [circle(3.1, 3.5, 3.1, 3.5, 45, 355) + [(3.6, 3.2)]]),
    "H": (5.2, [[(0, 0), (0, 7)], [(5.2, 0), (5.2, 7)],
        [(0, 3.6), (5.2, 3.6)]]),
    "I": (0.0, [[(0, 0), (0, 7)]]),
    "J": (3.0, [[(3, 7), (3, 1.6)] + circle(1.4, 1.6, 1.6, 1.6, 0, -140)]),
    "K": (4.8, [[(0, 0), (0, 7)], [(4.5, 7), (0.1, 2.9)],
        [(1.7, 4.3), (4.8, 0)]]),
    "L": (3.8, [[(0, 7), (0, 0), (3.8, 0)]]),
    "M": (6.4, [[(0, 0), (0.5, 7), (3.2, 2), (5.9, 7), (6.4, 0)]]),
    "N": (5.2, [[(0, 0), (0, 7), (5.2, 0), (5.2, 7)]]),
    "O": (6.2, [CIRCLE]),
    "P": (4.6, [[(0, 0), (0, 7), (2.6, 7)]
        + circle(2.6, 5.0, 2.0, 2.0, 90, -90) + [(0, 3)]]),
    "Q": (6.2, [CIRCLE, [(3.8, 2), (6, -0.4)]]),
    "R": (4.8, [[(0, 0), (0, 7), (2.6, 7)]
        + circle(2.6, 5.0, 2.0, 2.0, 90, -90) + [(0, 3)],
        [(2.4, 3), (4.8, 0)]]),
    "S": (4.6, [circle(2.4, 5.25, 2.0, 1.75, 35, 270)
        + circle(2.3, 1.75, 2.25, 1.75, 90, -145)]),
    "T": (5.0, [[(0, 7), (5, 7)], [(2.5, 7), (2.5, 0)]]),
    "U": (5.2, [[(0, 7), (0, 2.6)] + circle(2.6, 2.6, 2.6, 2.6, 180, 360)
        + [(5.2, 7)]]),
    "V": (5.4, [[(0, 7), (2.7, 0), (5.4, 7)]]),
    "W": (7.8, [[(0, 7), (1.9, 0), (3.9, 6), (5.9, 0), (7.8, 7)]]),
    "X": (4.8, [[(0, 7), (4.8, 0)], [(4.8, 7), (0, 0)]]),
    "Y": (5.0, [[(0, 7), (2.5, 3.2), (5, 7)], [(2.5, 3.2), (2.5, 0)]]),
    "Z": (4.8, [[(0, 7), (4.8, 7), (0, 0), (4.8, 0)]]),

    "0": (4.6, [circle(2.3, 3.5, 2.3, 3.5)]),
    "1": (1.8, [[(0, 5.6), (1.6, 7), (1.6, 0)]]),
    "2": (4.4, [circle(2.2, 4.9, 2.1, 2.1, 165, -35) + [(0, 0), (4.4, 0)]]),
    "3": (4.4, [circle(2.1, 5.3, 1.8, 1.7, 150, -90)
        + circle(2.1, 1.8, 2.2, 1.85, 90, -150)]),
    "4": (4.8, [[(3.6, 0), (3.6, 7), (0, 2.1), (4.8, 2.1)]]),
    "5": (4.4, [[(4, 7), (0.7, 7), (0.4, 4.0)]
        + circle(2.1, 2.3, 2.3, 2.3, 130, -145)]),
    "6": (4.6, [circle(2.3, 2.2, 2.3, 2.2), [(0.05, 2.6), (3.1, 7)]]),
    "7": (4.2, [[(0, 7), (4.2, 7), (1.4, 0)]]),
    "8": (4.6, [circle(2.3, 5.3, 1.8, 1.7), circle(2.3, 1.8, 2.25, 1.8)]),
    "9": (4.6, [circle(2.3, 4.8, 2.3, 2.2), [(4.55, 4.4), (1.5, 0)]]),

    ".": (0.0, [[(0, 0), (0, 0.02)]]),
    ",": (0.5, [[(0.5, 0.1), (0, -1.3)]]),
    "!": (0.0, [[(0, 7), (0, 2.3)], [(0, 0), (0, 0.02)]]),
    "?": (3.8, [circle(1.9, 5.2, 1.9, 1.8, 165, -60) + [(1.9, 2.3)],
        [(1.9, 0), (1.9, 0.02)]]),
    "'": (0.0, [[(0, 7.2), (0, 5.6)]]),
    "-": (2.6, [[(0, 2.7), (2.6, 2.7)]]),
    ":": (0.0, [[(0, 0.2), (0, 0.22)], [(0, 4.2), (0, 4.22)]]),
    "/": (3.0, [[(0, -0.8), (3, 7.6)]]),
}

PEN = 1.25                          # how thick
GAP = 1.15                          # between two letters
ABOVE, BELOW = 8.4, 3.0             # what a line takes


def draw_glyph(strokes, width, unit):
    """A picture of a letter, and where its base line is in it"""
    edge = PEN / 2 + 0.25
    size = ((width + 2 * edge) * unit, (ABOVE + BELOW) * unit)
    big = Image.new("L", (round(size[0] * BIG), round(size[1] * BIG)))
    draw = ImageDraw.Draw(big)
    for stroke in strokes:
        textures.line(draw, [((x + edge) * unit * BIG,
            (ABOVE - y) * unit * BIG) for x, y in stroke], PEN * unit * BIG)
    small = (max(round(size[0]), 1), max(round(size[1]), 1))
    return big.resize(small, Image.LANCZOS)


def write_size(folder, points, page):
    """fontImage_<points>.dat, and the one page with its letters"""
    unit = points / 10.0
    sheet = Image.new("L", (page, page))
    x = y = row = 0
    places = {}

    for char, (width, strokes) in GLYPHS.items():
        image = draw_glyph(strokes, width, unit)
        if x + image.width + 1 > page:
            x, y, row = 0, y + row + 1, 0
        assert y + image.height <= page, "the page is too small"
        sheet.paste(image, (x, y))
        places[char] = (x, y, image.width, image.height,
            round((width + PEN + GAP) * unit))
        x += image.width + 1
        row = max(row, image.height)

    white = Image.new("L", sheet.size, 255)
    name = f"font_{points}"
    textures.save(Image.merge("RGBA", [white, white, white, sheet]),
        folder / name)

    top = round(ABOVE * unit)
    out = b""
    for code in range(256):
        char = chr(code) if chr(code) in places else " "
        left, up, width, height, skip = places[char]
        out += struct.pack("<7i4fi32s", height, top, top - height, width, skip,
            width, height, left / page, up / page, (left + width) / page,
            (up + height) / page, 0, f"fonts/{name}".encode())
    out += struct.pack("<f64s", 48.0 / points, b"dapple")
    (folder / f"fontImage_{points}.dat").write_bytes(out)


def write(folder):
    folder.mkdir(parents=True, exist_ok=True)
    write_size(folder, 12, 128)
    write_size(folder, 24, 256)
    write_size(folder, 48, 512)
    write_name(folder.parent / "textures" / "dapple")
    write_console(folder.parent / "textures")


def write_console(folder):
    """The letters of the console: 16 by 16 cells, all as wide as another"""
    cell = 16
    unit = 1.3
    sheet = Image.new("L", (16 * cell, 16 * cell))
    for char, (width, strokes) in GLYPHS.items():
        letter = draw_glyph(strokes, width, unit)
        letter = letter.resize((min(letter.width, cell - 1), letter.height),
            Image.LANCZOS)
        row, column = divmod(ord(char), 16)
        sheet.paste(letter, (column * cell + (cell - letter.width) // 2,
            row * cell))
    white = Image.new("L", sheet.size, 255)
    textures.save(Image.merge("RGBA", [white, white, white, sheet]),
        folder / "bigchars")


def write_name(folder):
    """The name of the game, a letter up and a letter down"""
    size = (1200, 400)
    unit = 29
    letters = []
    x = 0.0
    for i, char in enumerate("Dapple"):
        width, strokes = GLYPHS[char]
        lift = 0.35 if i % 2 else -0.1
        letters.append([[((x + px) * unit, (py + lift) * unit)
            for px, py in stroke] for stroke in strokes])
        x += width + 2.0
    left = (size[0] - (x - 2.0) * unit) / 2

    def layer(pen, color, down=0):
        mask = Image.new("L", size, 0)
        draw = ImageDraw.Draw(mask)
        for strokes in letters:
            for stroke in strokes:
                textures.line(draw, [(left + px, 272 + down - py)
                    for px, py in stroke], pen)
        return mask, color

    image = Image.new("RGBA", size, (255, 250, 238, 0))
    for mask, color in (layer(68, "#e8a06a", 8), layer(64, "#fffaf0"),
            layer(35, "#ff7f6b")):
        image.paste(Image.new("RGB", size, color), (0, 0), mask)
        image.putalpha(ImageChops.lighter(image.getchannel("A"), mask))
    image = image.resize((768, 256), Image.LANCZOS)
    textures.save(image, folder / "name")
    image.save(PAGE / "name.png", optimize=True)
