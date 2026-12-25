"""The levels: what stands where, the maps, and proof that they can be solved.

The rules are those of game/Garden.cpp, written once more. The test of the
game plays the solutions found here, so the two can't drift apart unseen.
"""

import itertools
import math

import numpy as np

from pieces import PIECES

CELL = 32
CAMERA_YAW = 45.0
SUNS = np.linspace(0, 1, 101)

LETTERS = {"d": "daisy", "m": "mushroom", "T": "tree", "R": "rock",
    "p": "pot", "s": "sheep", "b": "bean"}


class Level:
    """`rows` are drawn as seen from above, with the sun behind them"""

    def __init__(self, title, hint, sun, rows, **settings):
        self.title = title
        self.hint = hint
        self.sun = sun
        self.settings = settings
        rows = rows.split()
        self.size = len(rows)
        self.pieces = []
        count = {}
        for y, row in enumerate(reversed(rows)):
            assert len(row) == self.size, title
            for x, letter in enumerate(row):
                if letter == ".":
                    continue
                kind = LETTERS[letter]
                count[kind] = count.get(kind, 0) + 1
                self.pieces.append((f"{kind}_{count[kind]}", kind, (x, y)))


def sun_position(size, time):
    around = math.radians(CAMERA_YAW + 108 - 216 * time)
    up = math.radians(17 + 36 * math.sin(math.pi * time))
    far = 1.7 + size * 0.76
    return (far * math.cos(around) * math.cos(up),
        far * math.sin(around) * math.cos(up), far * math.sin(up))


def blocks(shape, start, way):
    """Does a ball that is stretched come between a point and the light?"""
    x, y, z, rx, ry, rz = shape
    ax, ay, az = (start[0] - x) / rx, (start[1] - y) / ry, (start[2] - z) / rz
    wx, wy, wz = way[0] / rx, way[1] / ry, way[2] / rz
    closest = -(ax * wx + ay * wy + az * wz) / (wx * wx + wy * wy + wz * wz)
    closest = min(max(closest, 0.0), 1.0)
    return (ax + wx * closest) ** 2 + (ay + wy * closest) ** 2 \
        + (az + wz * closest) ** 2 < 1


def look(size, kinds, cells, time):
    """Which are lit by how many of their five points, and which have grown"""
    light = sun_position(size, time)
    middle = (size - 1) / 2
    places = [(x - middle, y - middle) for x, y in cells]

    def is_lit(index, dx, dy, height, casters):
        px, py = places[index][0] + dx, places[index][1] + dy
        way = (light[0] - px, light[1] - py, light[2] - height)
        return not any(blocks(shape, (px - x, py - y, height), way)
            for owner, (x, y), shapes in casters if owner != index
            for shape in shapes)

    def count(index, casters):
        height, reach = PIECES[kinds[index]].feels
        return sum(is_lit(index, x, y, height, casters) for x, y in
            ((0, 0), (reach, 0), (-reach, 0), (0, reach), (0, -reach)))

    order = sorted(range(len(kinds)), key=lambda i:
        (places[i][0] - light[0]) ** 2 + (places[i][1] - light[1]) ** 2)
    casters, grown = [], set()
    for i in order:
        piece = PIECES[kinds[i]]
        shapes = piece.casts
        if piece.grown and count(i, casters) >= 4:
            grown.add(i)
            shapes = piece.grown
        casters.append((i, places[i], shapes))
    return (lambda index: count(index, casters)), grown


def is_solved(size, kinds, cells, time):
    count, _ = look(size, kinds, cells, time)
    return all(count(i) >= 4 if PIECES[kind].wants == "sun" else count(i) <= 1
        for i, kind in enumerate(kinds) if PIECES[kind].wants)


def solutions(level):
    """Every way to put what moves, with the times of day at which it works"""
    kinds = [kind for _, kind, _ in level.pieces]
    cells = [cell for _, _, cell in level.pieces]
    moving = [i for i, k in enumerate(kinds) if PIECES[k].moves]
    fixed = {c for i, c in enumerate(cells) if i not in moving}
    free = [(x, y) for x in range(level.size) for y in range(level.size)
        if (x, y) not in fixed]

    found = []
    for places in itertools.permutations(free, len(moving)):
        # two of a kind are the same
        twins = any(kinds[moving[a]] == kinds[moving[b]]
            and places[a] > places[b]
            for a, b in itertools.combinations(range(len(moving)), 2))
        if twins:
            continue
        now = list(cells)
        for index, place in zip(moving, places):
            now[index] = place
        coarse = [t for t in SUNS[::4] if is_solved(level.size, kinds, now, t)]
        if coarse:
            times = [t for t in SUNS if is_solved(level.size, kinds, now, t)]
            found.append((now, times))
    return found


def best_time(times):
    """The middle of the longest stretch, and how long that is"""
    runs = np.split(np.array(times),
        np.where(np.diff(times) > 0.015)[0] + 1)
    longest = max(runs, key=len)
    return float(longest[len(longest) // 2]), len(longest)


# "shows" is what a hand points at until the player has touched something, and
# "shows_way" where it goes: a time of day for the sun, cells for a piece
LEVELS = [
    Level("Dapple", "Drag the sun", 0.1, """
        ....
        .T..
        ..d.
        ....
        """, shows="sun", shows_way="0.45"),
    Level("First shade", "A daisy wants sun. A mushroom wants shade.", 0.15, """
        ...d
        ....
        ...T
        ..m.
        """, shows="sun", shows_way="0.4"),
    Level("One tree for two", "Everybody has to be happy at the same time",
        0.45, """
        d...
        ....
        m...
        .mT.
        """),
    Level("On the move", "What has a pot can be moved", 0.35, """
        .dm..
        .....
        .....
        .....
        p..T.
        """, shows="pot_1", shows_way="1 1"),
    Level("Warm wool", "A sheep in the sun gets hot. Take it somewhere cool.",
        0.85, """
        mT..
        ..d.
        ....
        .s..
        """, shows="sheep_1", shows_way="1 0"),
    Level("The sprout", "A sprout grows as long as the sun is on it", 0.2, """
        d...
        ....
        ..mb
        ....
        """),
    Level("Two umbrellas", "One of them grows by itself", 0.1, """
        ..d..
        .m...
        mb...
        .....
        ..p..
        """),
    Level("Full house", "Everybody is here", 0.9, """
        .....
        mb...
        .d...
        ...ds
        T.p.m
        """),
    Level("The whole island", "Take your time", 0.05, """
        s..p..
        ..d...
        ..b..T
        .m....
        ......
        m.R.d.
        """),
    Level("A sunny day", "Thank you for playing!", 0.3, """
        d.T.d.
        ..s...
        ....bd
        d.p.m.
        ..R...
        d...d.
        """),
]


# the files

def number(value):
    return f"{value:.6g}"


def brush(low, high):
    """A box in the text of a map"""
    planes = []
    for axis in range(3):
        for side in (-1, 1):
            normal = [0, 0, 0]
            normal[axis] = side
            distance = -high[axis] if side > 0 else low[axis]
            planes.append(f"  ( {normal[0]} {normal[1]} {normal[2]} "
                f"{number(distance)} ) ( ( 0.01 0 0 ) ( 0 0.01 0 ) ) "
                '"dapple/nothing" 0 0 0')
    return "\n".join(["{", " brushDef3", " {", *planes, " }", "}"])


def box(half, wall):
    """The renderer draws a world that is closed, so this goes around it"""
    brushes = []
    for axis in range(3):
        for side in (-1, 1):
            low = [-half - wall] * 3
            high = [half + wall] * 3
            if side < 0:
                high[axis] = -half
            else:
                low[axis] = half
            brushes.append(brush(low, high))
    return brushes


def entity(settings, brushes=()):
    keys = [f'"{key}" "{value}"' for key, value in settings.items()]
    return "\n".join(["{", *keys, *brushes, "}"])


def write_map(level, index, solution, folder):
    middle = (level.size - 1) / 2
    world = {"classname": "worldspawn", "title": level.title,
        "hint": level.hint, "board": level.size, "sun": number(level.sun),
        **level.settings, "solution": solution}

    out = ["Version 2", "// Made by samples/dapple/make",
        entity(world, box(1536, 16))]
    for name, kind, (x, y) in level.pieces:
        out.append(entity({"classname": f"garden_{kind}", "name": name,
            "origin": f"{number((x - middle) * CELL)} "
                f"{number((y - middle) * CELL)} 0"}))
    (folder / f"garden_{index}.map").write_text("\n".join(out) + "\n")


def can_walk(level, moves):
    """One after the other, around what stands in the way"""
    cells = [cell for *_, cell in level.pieces]
    for index, target in moves:
        reached = {cells[index]}
        edge = list(reached)
        while edge:
            x, y = edge.pop()
            for cell in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if cell not in reached and cell not in cells \
                        and 0 <= min(cell) and max(cell) < level.size:
                    reached.add(cell)
                    edge.append(cell)
        if target not in reached:
            return False
        cells[index] = target
    return True


def solve(level):
    """The solution as text: where to put things, and then the sun"""
    found = solutions(level)
    assert found, f"{level.title} has no solution"

    cells, times = max(found, key=lambda s: best_time(s[1])[1])
    time, _ = best_time(times)
    moves = [(index, cell) for index, cell in enumerate(cells)
        if cell != level.pieces[index][2]]
    order = next(order for order in itertools.permutations(moves)
        if can_walk(level, order))
    steps = [f"{level.pieces[index][0]} {x} {y}" for index, (x, y) in order]
    return "; ".join([*steps, f"sun {time:.2f}"]), found


def write(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for index, level in enumerate(LEVELS):
        solution, found = solve(level)
        ways = ", ".join(f"{len(times)}%" for _, times in found[:6])
        print(f"garden_{index} {level.title}: {solution} "
            f"({len(found)} ways: {ways})")
        write_map(level, index, solution, folder)
