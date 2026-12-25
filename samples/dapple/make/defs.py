"""The entityDefs of the pieces, for the game and the editor."""

from pieces import PIECES


def shapes(casts):
    return ", ".join(" ".join(f"{v:g}" for v in cast) for cast in casts)


def entity_def(name, piece):
    keys = {
        "garden_piece": "1",
        "model": f"models/dapple/{name}.md5mesh",
        "angle": "225",
        "casts": shapes(piece.casts),
    }
    if piece.wants:
        keys["wants"] = piece.wants
    if piece.moves:
        keys["movable"] = "1"
    if piece.feels[0]:
        keys["feels"] = f"{piece.feels[0]:g} {piece.feels[1]:g}"
    if piece.grown:
        keys["casts_grown"] = shapes(piece.grown)
    keys["editor_mins"] = "-14 -14 0"
    keys["editor_maxs"] = "14 14 32"
    keys["editor_color"] = ".5 .9 .5"
    keys["editor_usage"] = piece.help

    lines = [f'\t"{key}"\t"{value}"' for key, value in keys.items()]
    return "\n".join([f"entityDef garden_{name} {{", *lines, "}"])


HEADER = """\
// What stands in the garden. Made by samples/dapple/make, from pieces.py
//
// casts        what throws its shadow: the middle and the radii of balls that
//              are stretched, in cells
// casts_grown  the same after it has grown in the sun
// wants        sun or shade
// feels        where it feels the sun: how high, and how far around
// movable      the player can move it
"""


def write(folder):
    folder.mkdir(parents=True, exist_ok=True)
    out = [HEADER, *(entity_def(*item) for item in PIECES.items())]
    (folder / "garden.def").write_text("\n\n".join(out) + "\n")
