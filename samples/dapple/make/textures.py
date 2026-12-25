"""The pictures: colours, skies, icons and what glows."""

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import palette

BIG = 4                             # drawn this much larger, then made smooth


def save(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path.with_suffix(".tga"), compression="tga_rle")


def colors(folder):
    """What the sun shows, and what is there without it. Where the sky can't
    see, a colour gets darker and warmer, not just black"""
    lit = np.zeros((palette.HEIGHT, palette.WIDTH, 3))
    sky = np.zeros_like(lit)
    deep = np.array([0.66, 0.52, 0.62])
    open_ = np.array([1.0, 1.0, 1.0])

    for i, name in enumerate(palette.NAMES):
        color = np.array(palette.rgb(name), float)
        rows = slice(i * palette.SWATCH, (i + 1) * palette.SWATCH)
        for y in range(palette.HEIGHT):
            light = 1.0 - y / (palette.HEIGHT - 1)
            lit[y, rows] = color * (0.88 + 0.12 * light)
            sky[y, rows] = color * (deep + (open_ - deep) * light)

    save(Image.fromarray(lit.clip(0, 255).astype("uint8")), folder / "palette")
    save(Image.fromarray(sky.clip(0, 255).astype("uint8")),
        folder / "palette_sky")


def gradient(stops, height=256, width=16):
    rows = np.linspace(0, 1, height)
    places = [s[0] for s in stops]
    colors_ = np.array([palette_color(s[1]) for s in stops], float)
    # a little noise hides the steps of eight bits
    noise = np.random.default_rng(1).uniform(-0.5, 0.5, (height, width, 1))
    out = np.stack([np.interp(rows, places, colors_[:, c]) for c in range(3)],
        axis=1)
    return Image.fromarray((out[:, None, :] + noise).round().clip(0, 255)
        .astype("uint8"))


def palette_color(text):
    return tuple(int(text[i:i + 2], 16) for i in (1, 3, 5))


SKIES = {
    "morning": ((0, "#9fb4ee"), (0.35, "#d9b8e8"), (0.6, "#ffc9c9"),
        (0.85, "#ffe0b8"), (1, "#fff0cf")),
    "noon": ((0, "#6fc3f2"), (0.45, "#a5defa"), (0.8, "#dcf5fb"),
        (1, "#fdf8e4")),
    "evening": ((0, "#7f7fd1"), (0.3, "#c88bc8"), (0.55, "#ff9f9b"),
        (0.8, "#ffc27a"), (1, "#ffe3a1")),
}


def disc(size, softness):
    y, x = np.mgrid[0:size, 0:size]
    r = np.hypot(x - (size - 1) / 2, y - (size - 1) / 2) / (size / 2)
    return softness(r)


def glow(folder):
    fall = disc(128, lambda r: np.clip(1 - r, 0, 1) ** 2.2)
    save(Image.fromarray((fall * 255).astype("uint8")).convert("RGB"),
        folder / "glow")

    # what lies under things, where they touch the ground
    soft = disc(64, lambda r: np.clip(1 - r, 0, 1) ** 1.3)
    save(Image.fromarray(255 - (soft * 120).astype("uint8")).convert("RGB"),
        folder / "contact")


# icons, white, the game gives them their colour

def icon(draw_it, size=128):
    image = Image.new("L", (size * BIG, size * BIG))
    draw_it(ImageDraw.Draw(image), size * BIG)
    alpha = image.resize((size, size), Image.LANCZOS)
    return Image.merge("RGBA", [Image.new("L", (size, size), 255)] * 3
        + [alpha])


def arc(draw, middle, radius, start, end, width, ink=255):
    """With round ends, in degrees clockwise from the right"""
    x, y = middle
    outer = radius + width / 2
    draw.arc((x - outer, y - outer, x + outer, y + outer), start, end, ink,
        round(width))
    for a in np.radians((start, end)):
        dot(draw, (x + radius * np.cos(a), y + radius * np.sin(a)), width / 2,
            ink)


def dot(draw, middle, radius, ink=255):
    x, y = middle
    draw.ellipse((x - radius, y - radius, x + radius, y + radius), ink)


def line(draw, points, width, ink=255):
    draw.line(points, ink, round(width), joint="curve")
    for point in points:
        dot(draw, point, width / 2, ink)


def draw_sun(d, s):
    dot(d, (s / 2, s / 2), s * 0.2)
    for i in range(8):
        a = np.pi / 4 * i
        line(d, [(s / 2 + r * s * np.cos(a), s / 2 + r * s * np.sin(a))
            for r in (0.31, 0.41)], s * 0.075)


def draw_shade(d, s):
    """A cloud"""
    for x, y, r in ((0.3, 0.58, 0.15), (0.48, 0.44, 0.2), (0.68, 0.56, 0.17)):
        dot(d, (x * s, y * s), r * s)
    d.rounded_rectangle((0.16 * s, 0.52 * s, 0.84 * s, 0.74 * s), 0.11 * s,
        255)


def draw_undo(d, s):
    arc(d, (0.52 * s, 0.55 * s), 0.24 * s, -150, 110, 0.09 * s)
    d.polygon([(0.14 * s, 0.42 * s), (0.44 * s, 0.24 * s),
        (0.44 * s, 0.58 * s)], 255)


def draw_restart(d, s):
    arc(d, (0.5 * s, 0.53 * s), 0.27 * s, 0, 285, 0.09 * s)
    d.polygon([(0.53 * s, 0.09 * s), (0.86 * s, 0.32 * s),
        (0.5 * s, 0.46 * s)], 255)


def draw_note(d, s):
    dot(d, (0.33 * s, 0.68 * s), 0.12 * s)
    dot(d, (0.67 * s, 0.6 * s), 0.12 * s)
    line(d, [(0.42 * s, 0.66 * s), (0.42 * s, 0.28 * s),
        (0.76 * s, 0.21 * s), (0.76 * s, 0.58 * s)], 0.07 * s)
    line(d, [(0.42 * s, 0.34 * s), (0.76 * s, 0.27 * s)], 0.08 * s)


def draw_silent(d, s):
    draw_note(d, s)
    line(d, [(0.2 * s, 0.2 * s), (0.82 * s, 0.82 * s)], 0.17 * s, 0)
    line(d, [(0.2 * s, 0.2 * s), (0.82 * s, 0.82 * s)], 0.075 * s)


def draw_bubble(d, s):
    dot(d, (0.5 * s, 0.43 * s), 0.39 * s)
    d.polygon([(0.38 * s, 0.76 * s), (0.62 * s, 0.76 * s),
        (0.5 * s, 0.95 * s)], 255)


def draw_dot(d, s):
    dot(d, (0.5 * s, 0.5 * s), 0.48 * s)


def draw_ring(d, s):
    dot(d, (0.5 * s, 0.5 * s), 0.48 * s)
    dot(d, (0.5 * s, 0.5 * s), 0.4 * s, 0)


def draw_hand(d, s):
    """An arrow to both sides"""
    line(d, [(0.2 * s, 0.5 * s), (0.8 * s, 0.5 * s)], 0.09 * s)
    for side in (-1, 1):
        line(d, [((0.5 + side * 0.17) * s, 0.36 * s),
            ((0.5 + side * 0.32) * s, 0.5 * s),
            ((0.5 + side * 0.17) * s, 0.64 * s)], 0.09 * s)


def draw_petal(d, s):
    d.ellipse((0.3 * s, 0.08 * s, 0.7 * s, 0.92 * s), 255)


def draw_leaf(d, s):
    d.pieslice((0.02 * s, 0.2 * s, 0.98 * s, 1.16 * s), 212, 328, 255)
    d.pieslice((0.02 * s, -0.16 * s, 0.98 * s, 0.8 * s), 32, 148, 255)


ICONS = {
    "sun": draw_sun, "shade": draw_shade, "undo": draw_undo,
    "restart": draw_restart, "sound": draw_note, "silent": draw_silent,
    "bubble": draw_bubble, "dot": draw_dot, "ring": draw_ring,
    "move": draw_hand, "petal": draw_petal,
}


def shadowed(image, blur=5, strength=90):
    """A soft shadow for what lies on a bright sky"""
    alpha = image.getchannel("A").filter(ImageFilter.GaussianBlur(blur))
    return Image.eval(alpha, lambda a: a * strength // 255)


def write(folder):
    colors(folder)
    glow(folder)
    for name, stops in SKIES.items():
        save(gradient(stops), folder / f"sky_{name}")
    for name, draw_it in ICONS.items():
        save(icon(draw_it), folder / "icons" / name)
