"""The colours of the game, and where each is in the palette texture.

A vertex says with u which colour it has and with v how much of the sky it
sees: 0 is a corner that no light reaches, 1 is open to the sky.
"""

COLORS = {
    "grass": "#a8d67c",
    "grass_alt": "#97ca70",
    "grass_edge": "#86bf68",
    "soil": "#dba071",
    "soil_dark": "#bd8059",
    "stone": "#d9d0c3",
    "stone_dark": "#b7aa9e",
    "trunk": "#a9744f",
    "leaf": "#6fc27a",
    "leaf_light": "#95d86f",
    "leaf_dark": "#4ea678",
    "blossom": "#ffb0c4",
    "pot": "#ee8f63",
    "pot_rim": "#f7a87c",
    "yellow": "#ffd046",
    "orange": "#ff9d4d",
    "coral": "#ff7f73",
    "pink": "#ff9fc0",
    "cream": "#fff1dc",
    "white": "#fffaf2",
    "wool": "#fff6e8",
    "lavender": "#b8a2f2",
    "cap": "#f4695f",
    "cap_light": "#ff8a77",
    "stem": "#8ccf63",
    "bean": "#4fc39a",
    "bean_light": "#7fe0b0",
    "ink": "#4a3540",
    "blush": "#ff8d8d",
    "face": "#7d626d",
    "cloud": "#ffffff",
    "sun": "#ffcf3f",
    "sun_ray": "#ffb52e",
    "sun_path": "#fff6d8",
    "mouth": "#c4475a",
}

NAMES = list(COLORS)
SWATCH = 8                          # pixels, so that neighbours don't mix
WIDTH = 512
HEIGHT = 64

assert len(NAMES) * SWATCH <= WIDTH


def u(name):
    return (NAMES.index(name) + 0.5) * SWATCH / WIDTH


def rgb(name):
    text = COLORS[name]
    return tuple(int(text[i:i + 2], 16) for i in (1, 3, 5))
