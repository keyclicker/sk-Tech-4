"""The models: everything on the island, the island, the sun, the clouds."""

import numpy as np

from mesh import (Model, Shape, ball, card, dome, lathe, lumps, petal, smoothstep,
    tube, weld)
from pieces import PIECES

# hulls are a little smaller than what is seen, see Model.casts
INSIDE = 0.93


def hulls(casts, joints):
    """The ellipsoids that the rules of the game know, on their joints"""
    shapes = []
    for (x, y, z, rx, ry, rz), joint in zip(casts, joints):
        shapes.append(ball(1.0, 14, 8).scale(rx * INSIDE, ry * INSIDE,
            rz * INSIDE).move(x, y, z).on(joint))
    return shapes


def ground(model, radius):
    """The soft dark spot under a thing. It stays below when that jumps"""
    model.joints["ground"] = ("root", (0, 0, 0))
    model.add(card(radius, "dapple/contact").move(0, 0, 0.026).on("ground"))


# faces: two eyes that blink, a mouth for each mood. All look along x

def face(at, size=1.0, tilt=0.0, ink="ink", blush=True, mood=("glad", "sad")):
    x, y, z = at
    shapes = []

    def place(shape):
        return shape.turn((0, 1, 0), -tilt).move(x, y, z)

    for side in (-1, 1):
        eye = ball(1.0, 10, 8).scale(0.022 * size, 0.032 * size, 0.045 * size)
        eye.paint(ink).shade(1.0).move(0, side * 0.085 * size, 0)
        shapes.append(place(eye).on("eyes"))

        glint = ball(1.0, 6, 4).scale(0.012 * size)
        glint.paint("white").shade(1.0)
        glint.move(0.02 * size, side * 0.085 * size + 0.01 * size,
            0.02 * size)
        shapes.append(place(glint).on("eyes"))

        if blush:
            cheek = ball(1.0, 10, 6).scale(0.01 * size, 0.034 * size,
                0.022 * size)
            cheek.paint("blush").shade(1.0)
            cheek.move(-0.004 * size, side * 0.145 * size, -0.05 * size)
            shapes.append(place(cheek).on(mood[0]))

    smile = tube([(0.006 * size, w * 0.045 * size,
        (abs(w) ** 2 * 0.03 - 0.06) * size)
        for w in np.linspace(-1, 1, 7)], 0.011 * size, 6)
    shapes.append(place(smile.paint("mouth").shade(1.0)).on(mood[0]))

    frown = ball(1.0, 8, 6).scale(0.012 * size, 0.018 * size, 0.022 * size)
    frown.paint(ink).shade(1.0).move(0, 0, -0.055 * size)
    shapes.append(place(frown).on(mood[1]))
    return shapes


def face_joints(parent, at):
    return {name: (parent, at) for name in ("eyes", "glad", "sad")}


def blades(random, x, y, size=1.0, count=3):
    """A tuft of grass"""
    shapes = []
    for i in range(count):
        blade = petal(0.17 * size * random.uniform(0.8, 1.2), 0.05 * size,
            0.025 * size, 0.05 * size)
        blade.turn((0, 1, 0), -random.uniform(50, 78))
        blade.turn((0, 0, 1), 360 / count * i + random.uniform(0, 60))
        shapes.append(blade.paint("grass_edge" if i % 2 else "leaf_light")
            .shade(0.75).move(x, y, -0.01))
    return shapes


# on the board

def daisy():
    head = (0.0, 0.0, 0.42)
    lean = 52                       # the flower looks at the camera
    ahead = np.array([np.sin(np.radians(lean)), 0, np.cos(np.radians(lean))])
    front = tuple(np.array(head) + 0.066 * ahead + (0.012, 0, 0.015))

    model = Model("daisy", {
        "stem": ("root", (0, 0, 0)),
        "head": ("stem", head),
        **{f"petal{i}": ("head", head) for i in range(9)},
        **face_joints("head", front),
    })

    model.add(tube([(0.0, 0, -0.02), (-0.035, 0, 0.12), (-0.05, 0, 0.27),
        (-0.02, 0, 0.4)], [0.034, 0.03, 0.028, 0.026])
        .paint("stem").on("stem"))
    for side in (-1, 1):
        leaf = petal(0.24, 0.13, 0.03, 0.07).turn((0, 1, 0), -22)
        model.add(leaf.turn((0, 0, 1), side * 105).move(-0.02, 0, 0.05)
            .paint("leaf_light").on("stem"))

    middle = ball(1.0, 18, 10).scale(0.135, 0.135, 0.07).shade(0.86)
    model.add(middle.paint("yellow").turn((0, 1, 0), lean).move(*head)
        .on("head"))

    for i in range(9):
        leaf = petal(0.17, 0.135, 0.045, 0.03).move(0.1, 0, 0)
        leaf.paint(lambda p: "white").shade(0.86)
        leaf.turn((0, 0, 1), i * 40).turn((0, 1, 0), lean).move(*head)
        model.add(leaf.on(f"petal{i}"))

    model.add(*face(front, 0.92, tilt=84 - lean))

    model.casts(*hulls(PIECES["daisy"].casts, ["head"]))
    ground(model, 0.3)
    return model


def mushroom():
    model = Model("mushroom", {
        "body": ("root", (0, 0, 0)),
        "cap": ("body", (0, 0, 0.35)),
        **face_joints("body", (0.17, 0, 0.21)),
    })
    model.add(lathe([(0, -0.02), (0.14, -0.02), (0.185, 0.04), (0.19, 0.12),
        (0.175, 0.26), (0.14, 0.39), (0, 0.41)], 20)
        .paint("cream").shade(0.6).on("body"))

    cap = dome(0.33, 0.27, 0.04, 26, 9).move(0, 0, 0.35)
    cap.paint(lambda p: "cream" if p[2] < 0.352 else "cap").shade(0.6)
    model.add(cap.on("cap"))

    spots = [(0, 90, 0.075), (0, 42, 0.062), (72, 38, 0.055), (144, 44, 0.06),
        (216, 36, 0.055), (288, 45, 0.06), (36, 14, 0.036), (108, 12, 0.03),
        (324, 13, 0.034), (252, 13, 0.03)]
    for around, up, size in spots:
        a, b = np.radians(around + 18), np.radians(up)
        at = np.array([0.33 * np.cos(b) * np.cos(a),
            0.33 * np.cos(b) * np.sin(a), 0.27 * np.sin(b)])
        spot = ball(1.0, 12, 6).scale(size, size, 0.018).paint("white")
        spot.turn((0, 1, 0), 90 - up).turn((0, 0, 1), around + 18)
        model.add(spot.shade(0.85).move(*at).move(0, 0, 0.35).on("cap"))

    model.add(*face((0.19, 0, 0.21), 1.2, tilt=2))
    model.casts(*hulls(PIECES["mushroom"].casts, ["cap"]))
    ground(model, 0.36)
    return model


def tree():
    model = Model("tree", {"crown": ("root", (0, 0, 0.75))})
    bark = tube([(0, 0, -0.03), (0.01, 0, 0.15), (-0.01, 0.01, 0.5),
        (0, 0, 0.95)], [0.13, 0.1, 0.085, 0.07], 12)
    model.add(bark.paint("trunk"))
    for a in (20, 140, 260):
        root = tube([(0.05, 0, 0.09), (0.14, 0, 0.02), (0.2, 0, -0.02)],
            [0.05, 0.04, 0.02], 8)
        model.add(root.turn((0, 0, 1), a).paint("trunk"))

    leaves = lumps(ball(0.53, 26, 16), 0.07, 3)
    leaves.paint(lambda p: "leaf").shade(0.42)
    model.add(leaves.move(0, 0, 1.3).on("crown"))
    random = np.random.default_rng(5)
    for i in range(9):
        a, b = i * 2.4, 0.15 + 0.13 * i
        at = 0.44 * np.array([np.cos(a) * np.cos(b), np.sin(a) * np.cos(b),
            np.sin(b)])
        bump = lumps(ball(random.uniform(0.15, 0.21), 14, 8), 0.05, i)
        model.add(bump.paint("leaf_light" if i % 3 == 0 else "leaf")
            .shade(0.6).move(*at).move(0, 0, 1.3).on("crown"))

    model.casts(*hulls(PIECES["tree"].casts, ["root", "crown"]))
    ground(model, 0.42)
    return model


def rock():
    model = Model("rock", {})
    stone = lumps(ball(1.0, 18, 12), 0.13, 11, 2.2).scale(0.42, 0.37, 0.31)
    model.add(stone.paint("stone").shade(0.45).move(0, 0, 0.16))
    small = lumps(ball(1.0, 12, 8), 0.12, 4, 2.2).scale(0.15, 0.13, 0.12)
    model.add(small.paint("stone_dark").shade(0.5).move(0.3, 0.27, 0.05))
    moss = lumps(ball(1.0, 16, 8), 0.1, 8).scale(0.25, 0.22, 0.07)
    model.add(moss.paint("leaf_light").shade(0.8).move(-0.06, 0.02, 0.44))
    model.casts(*hulls(PIECES["rock"].casts, ["root"]))
    ground(model, 0.62)
    return model


def pot():
    model = Model("pot", {
        "body": ("root", (0, 0, 0)),
        "crown": ("body", (0, 0, 0.45)),
        **face_joints("body", (0.24, 0, 0.18)),
    })
    model.add(lathe([(0, 0.0), (0.17, 0.0), (0.195, 0.025), (0.25, 0.27),
        (0.25, 0.28)], 24).paint("pot").shade(0.5).on("body"))
    model.add(lathe([(0.2, 0.27), (0.27, 0.265), (0.29, 0.285), (0.29, 0.345),
        (0.27, 0.365), (0.235, 0.365), (0.225, 0.33), (0, 0.33)], 24)
        .paint(lambda p: "soil_dark" if p[2] in (0.33,) else "pot_rim")
        .shade(0.6).on("body"))
    model.add(tube([(0, 0, 0.3), (0.012, 0, 0.5), (0, 0, 0.8)],
        [0.05, 0.042, 0.04], 10).paint("trunk").on("body"))

    leaves = lumps(ball(0.43, 24, 14), 0.045, 21).paint("leaf_light")
    model.add(leaves.shade(0.45).move(0, 0, 1.08).on("crown"))
    random = np.random.default_rng(9)
    for i in range(13):
        a, b = i * 2.4 + 0.5, np.arcsin(-0.55 + 1.5 * i / 12.5)
        at = 0.43 * np.array([np.cos(a) * np.cos(b), np.sin(a) * np.cos(b),
            np.sin(b)])
        fruit = ball(random.uniform(0.042, 0.058), 10, 7).paint("orange")
        model.add(fruit.shade(0.7).move(*at).move(0, 0, 1.08).on("crown"))

    model.add(*face((0.236, 0, 0.18), 1.3, tilt=-10))
    model.casts(*hulls(PIECES["pot"].casts, ["body", "body", "crown"]))
    ground(model, 0.4)
    return model


def sheep():
    head = (0.37, 0, 0.5)
    model = Model("sheep", {
        "body": ("root", (0, 0, 0.12)),
        "head": ("body", head),
        **face_joints("head", (0.5, 0, 0.51)),
        **{f"leg{i}": ("root", (x, y, 0.2)) for i, (x, y) in enumerate(
            ((0.2, 0.13), (0.2, -0.13), (-0.2, 0.13), (-0.2, -0.13)))},
    })
    for i, (x, y) in enumerate(((0.2, 0.13), (0.2, -0.13), (-0.2, 0.13),
            (-0.2, -0.13))):
        model.add(tube([(x, y, 0.22), (x, y, 0.0)], 0.05, 8).paint("face")
            .on(f"leg{i}"))

    wool = ball(1.0, 24, 14).scale(0.38, 0.29, 0.25).shade(0.55)
    model.add(wool.paint("wool").move(0, 0, 0.4).on("body"))
    for i in range(22):
        a, b = i * 2.4, np.arcsin(-0.75 + 1.72 * i / 22)
        at = np.array([0.35 * np.cos(a) * np.cos(b),
            0.27 * np.sin(a) * np.cos(b), 0.23 * np.sin(b)])
        tuft = ball(0.105, 10, 7).paint("wool").shade(0.62)
        model.add(tuft.move(*at).move(0, 0, 0.4).on("body"))
    model.add(ball(0.08, 10, 7).paint("wool").shade(0.7)
        .move(-0.4, 0, 0.45).on("body"))

    skull = ball(1.0, 16, 10).scale(0.15, 0.13, 0.15).paint("face")
    model.add(skull.shade(0.75).move(*head).on("head"))
    for x, y, z, size in ((0.33, 0, 0.64, 0.1), (0.36, 0.07, 0.62, 0.075),
            (0.36, -0.07, 0.62, 0.075)):
        model.add(ball(size, 10, 7).paint("wool").shade(0.7).move(x, y, z)
            .on("head"))
    for side in (-1, 1):
        ear = petal(0.15, 0.09, 0.04, -0.03).turn((0, 0, 1), side * 85)
        model.add(ear.paint("face").shade(0.7)
            .move(0.35, side * 0.1, 0.53).on("head"))
    model.add(*face((0.505, 0, 0.51), 0.85, tilt=4, ink="white",
        mood=("glad", "sad")))

    model.casts(*hulls(PIECES["sheep"].casts, ["body"]))
    ground(model, 0.55)
    return model


def bean():
    """Small as it is made. The game stretches the stem and the leaf"""
    model = Model("bean", {
        "stem": ("root", (0, 0, 0)),
        "top": ("root", (0, 0, 0.2)),
        "leaf": ("top", (0, 0, 0.2)),
        **face_joints("top", (0.1, 0, 0.17)),
    })
    model.add(lathe([(0, -0.02), (0.15, -0.02), (0.13, 0.02), (0.07, 0.045),
        (0, 0.05)], 14).paint("soil_dark").shade(0.7))
    # a stem of height one, the game scales it
    model.add(tube([(0.04 * np.sin(z * 9), 0.03 * np.cos(z * 9), z)
        for z in np.linspace(0, 1, 14)], 0.045, 10).paint("bean")
        .shade(0.7).on("stem"))

    model.add(ball(1.0, 16, 10).scale(0.115, 0.115, 0.13).paint("bean_light")
        .shade(0.7).move(0, 0, 0.17).on("top"))
    model.add(*face((0.11, 0, 0.185), 0.75, tilt=4))

    # an umbrella of five parts, as wide as when it is grown
    for i in range(5):
        part = petal(0.63, 0.62, 0.05, -0.13).turn((0, 1, 0), 3)
        part.paint(lambda p: "bean" if np.hypot(*p[:2]) > 0.18
            else "bean_light").shade(0.6)
        model.add(part.turn((0, 0, 1), i * 72 + 36).move(0, 0, 0.3)
            .on("leaf"))
    model.add(ball(0.07, 10, 6).scale(1, 1, 0.8).paint("bean_light")
        .move(0, 0, 0.32).on("leaf"))

    grown = PIECES["bean"].grown[1]
    model.casts(ball(1.0, 16, 6).scale(grown[3] * INSIDE, grown[4] * INSIDE,
        0.05).move(0, 0, 0.27).on("leaf"))
    model.casts(ball(1.0, 10, 6).scale(0.09, 0.09, 0.1).move(0, 0, 0.17)
        .on("top"))
    ground(model, 0.28)
    return model


# the island

def outline(a, half, seed):
    """How far the edge is from the middle, in this direction"""
    corner = (np.abs(np.cos(a)) ** 5 + np.abs(np.sin(a)) ** 5) ** (-1 / 5)
    wave = 0.03 * np.sin(5 * a + seed) + 0.025 * np.sin(9 * a + 2 * seed)
    return half * corner + wave


def island(cells):
    model = Model(f"island{cells}", {})
    half = cells / 2 + 0.42
    seed = cells * 1.7
    sides = 72
    random = np.random.default_rng(cells)

    # the ground, a ring of grass that hangs over, and earth below
    rings = [
        (1.0, 0.0, "grass_edge"), (1.035, -0.05, "grass_edge"),
        (1.04, -0.13, "grass_edge"), (1.0, -0.24, "grass_edge"),
        (0.97, -0.23, "soil"), (0.965, -0.4, "soil"),
        (0.94, -0.66, "soil"), (0.93, -0.69, "soil_dark"),
        (0.88, -1.0, "soil_dark"), (0.85, -1.03, "soil"),
        (0.7, -1.4, "soil"), (0.5, -1.8, "soil_dark"),
        (0.22, -2.3, "soil_dark"), (0.0, -2.5, "soil_dark"),
    ]
    points, colors, light, tris = [], [], [], []
    for r, (part, z, color) in enumerate(rings):
        for i in range(sides):
            a = 2 * np.pi * i / sides
            edge = outline(a, half, seed) * part
            rough = 0.0
            if r > 4:
                rough = 0.09 * np.sin(i * 1.7 + r * 2.1) \
                    + 0.05 * np.sin(i * 0.61 + r)
            drip = 0.07 * np.sin(i * 1.3) * np.sin(i * 0.47 + 1) \
                if r == 3 else 0.0
            points.append((edge * np.cos(a) * (1 + rough * 0.5),
                edge * np.sin(a) * (1 + rough * 0.5), z + drip + rough * 0.6))
            colors.append(color)
            light.append(1.0 if r == 0 else 0.92 if r == 1 else 0.7 if r == 2
                else 0.55 if r == 3 else 0.35 if r == 4
                else 0.85 - 0.04 * r)
    for r in range(len(rings) - 1):
        for i in range(sides):
            a, b = r * sides + i, r * sides + (i + 1) % sides
            c, d = a + sides, b + sides
            tris += [(a, d, b), (a, c, d)]
    model.add(Shape(np.array(points), np.array(tris), colors,
        light=np.array(light)))

    # the lawn up to the edge. Points on a grid, so nothing is stretched
    top = [(0.0, 0.0, 0.0)] + points[:sides]
    fan = [(0, 1 + i, 1 + (i + 1) % sides) for i in range(sides)]
    model.add(Shape(np.array(top), np.array(fan), ["grass_edge"] * len(top),
        light=np.ones(len(top))))

    # the cells
    for x in range(cells):
        for y in range(cells):
            color = "grass" if (x + y) % 2 else "grass_alt"
            tile = plate(0.485, 0.1, 0.012)
            model.add(tile.paint(color).move(x - (cells - 1) / 2,
                y - (cells - 1) / 2, 0.0))

    # tufts and pebbles where nothing is played
    for i in range(cells * 7):
        a = 2 * np.pi * (i + random.uniform(-0.3, 0.3)) / (cells * 7)
        edge = outline(a, half, seed) - random.uniform(0.08, 0.2)
        x, y = edge * np.cos(a), edge * np.sin(a)
        if max(abs(x), abs(y)) < cells / 2 + 0.12:
            continue
        kind = random.integers(5)
        if kind < 3:
            model.add(*blades(random, x, y, random.uniform(0.7, 1.1)))
        elif kind == 3:
            size = random.uniform(0.05, 0.09)
            model.add(lumps(ball(size, 10, 6), 0.1, i).scale(1.2, 1, 0.7)
                .paint("stone").shade(0.7).move(x, y, 0.02))
        else:
            model.add(*flowerlet(random, x, y))

    # stones that stick out of the earth
    for i in range(cells * 3):
        a = 2 * np.pi * i / (cells * 3) + random.uniform(-0.1, 0.1)
        part = random.uniform(0.55, 0.9)
        z = -0.35 - (1 - part) * 2.1
        edge = outline(a, half, seed) * part
        size = random.uniform(0.08, 0.17)
        model.add(lumps(ball(size, 12, 8), 0.12, i).paint("stone_dark")
            .shade(0.35).move(edge * np.cos(a), edge * np.sin(a), z))
    return model


def flowerlet(random, x, y):
    color = ("white", "pink", "yellow", "lavender")[random.integers(4)]
    shapes = [tube([(x, y, 0), (x, y, 0.09)], 0.012, 5).paint("stem")]
    for i in range(5):
        shapes.append(petal(0.05, 0.045, 0.02).turn((0, 0, 1), i * 72)
            .move(x, y, 0.095).paint(color).shade(0.9))
    shapes.append(ball(0.018, 7, 5).paint("orange").move(x, y, 0.1))
    return shapes


def plate(half, round_by, height):
    """A tile with round corners, just above the lawn"""
    ring = []
    for corner in range(4):
        middle = np.array([(1, 1), (-1, 1), (-1, -1), (1, -1)][corner]) \
            * (half - round_by)
        for a in np.linspace(0, np.pi / 2, 5) + corner * np.pi / 2:
            ring.append(middle + round_by * np.array([np.cos(a), np.sin(a)]))
    ring = np.array(ring)
    n = len(ring)

    points = [(0, 0, height)]
    points += [(x, y, height) for x, y in ring]
    tris = [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    return Shape(np.array(points, float), np.array(tris),
        light=np.ones(len(points)))


# the sky

def sun():
    """It looks along x, like everybody. The game turns it to the camera"""
    front = (0.3, 0, 0.0)
    model = Model("sun", {"rays": ("root", (0, 0, 0)),
        **face_joints("root", front)})
    model.add(card(1.15, "dapple/glow", "x").move(-0.34, 0, 0))

    disc = ball(0.34, 28, 16).paint("sun").shade(0.75)
    model.add(disc.of("dapple/bright"))
    for i in range(10):
        ray = ball(1.0, 10, 8).scale(0.035, 0.052, 0.095 if i % 2 else 0.12)
        ray.move(-0.05, 0, 0.47).turn((1, 0, 0), i * 36).paint("sun_ray")
        model.add(ray.shade(1.0).of("dapple/bright").on("rays"))
    for shape in face((0.325, 0, 0.0), 1.25, tilt=0):
        model.add(shape.of("dapple/bright"))
    return model


def path():
    """The dots of the way of the sun, all at the origin"""
    model = Model("path", {f"dot{i}": ("root", (0, 0, 0)) for i in range(25)})
    for i in range(25):
        dot = ball(0.045, 8, 6).paint("sun_path").shade(1.0)
        model.add(dot.of("dapple/bright").on(f"dot{i}"))
    return model


def cloud(number):
    model = Model(f"cloud{number}", {})
    random = np.random.default_rng(number * 31)
    count = 7 + number
    for i in range(count):
        part = i / (count - 1) * 2 - 1
        size = (0.75 - 0.42 * part ** 2) * random.uniform(0.85, 1.1)
        puff = ball(size, 18, 12).scale(1, 1, 0.8).shade(0.35)
        puff.of("dapple/bright")
        model.add(puff.paint("cloud").move(random.uniform(-0.25, 0.25),
            part * 1.6, size * 0.45 + random.uniform(-0.05, 0.1)))
    return model


def write(folder):
    folder.mkdir(parents=True, exist_ok=True)
    models = [daisy(), mushroom(), tree(), rock(), pot(), sheep(), bean(),
        *(island(cells) for cells in (4, 5, 6)), cloud(1), cloud(2), sun(), path()]
    for model in models:
        model.write(folder)
        print(f"{model.name}: {model.triangles()} triangles, "
            f"{len(model.joints)} joints")
