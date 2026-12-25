"""What stands on the board: how it is lit, what it wants, what it throws.

The generator of the models, the search for solutions and, through the
entityDefs, the game all take it from here. Sizes are in cells.
"""

from dataclasses import dataclass


@dataclass
class Piece:
    help: str
    casts: list                     # ellipsoids: a center and three radii
    wants: str = ""                 # sun or shade
    moves: bool = False
    feels: tuple = (0.0, 0.0)       # where it looks for the sun: height, reach
    grown: list = None              # what it throws instead, in the sun


PIECES = {
    "daisy": Piece(
        help="A flower. It opens in the sun.",
        casts=[(0, 0, 0.42, 0.21, 0.21, 0.2)],
        wants="sun",
        feels=(0.45, 0.15),
    ),
    "mushroom": Piece(
        help="It is happy in the shade.",
        casts=[(0, 0, 0.45, 0.28, 0.28, 0.17)],
        wants="shade",
        feels=(0.5, 0.16),
    ),
    "tree": Piece(
        help="A tree. It stays where it is.",
        casts=[(0, 0, 0.45, 0.085, 0.085, 0.55),
            (0, 0, 1.3, 0.5, 0.5, 0.5)],
    ),
    "rock": Piece(
        help="A rock, too low for shade but in the morning and the evening.",
        casts=[(0, 0, 0.16, 0.4, 0.36, 0.3)],
    ),
    "pot": Piece(
        help="A small tree in a pot, which the player can move.",
        casts=[(0, 0, 0.17, 0.24, 0.24, 0.24),
            (0, 0, 0.6, 0.06, 0.06, 0.45),
            (0, 0, 1.08, 0.41, 0.41, 0.41)],
        moves=True,
    ),
    "sheep": Piece(
        help="A sheep, which the player can move. It is hot in its wool.",
        casts=[(0, 0, 0.4, 0.4, 0.3, 0.27)],
        wants="shade",
        feels=(0.5, 0.17),
        moves=True,
    ),
    "bean": Piece(
        help="A sprout. In the sun it grows an umbrella of a leaf.",
        casts=[(0, 0, 0.2, 0.1, 0.1, 0.14)],
        feels=(0.2, 0.1),
        grown=[(0, 0, 0.65, 0.05, 0.05, 0.7),
            (0, 0, 1.4, 0.6, 0.6, 0.1)],
    ),
}
