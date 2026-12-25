"""Soft shapes of triangles, and the .md5mesh files of the engine.

Shapes are built in cells of the board, z is up and x is where a face looks.
"""

from dataclasses import dataclass, field

import numpy as np

import palette

CELL = 32.0                         # engine units
CLAY = "dapple/clay"
SHADOW = "dapple/shadow"
TO_CAMERA = np.array([0.8, 0.0, 0.6])


def smoothstep(low, high, x):
    t = np.clip((x - low) / (high - low), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def rotation(axis, degrees):
    """A matrix for column vectors"""
    x, y, z = np.asarray(axis, float) / np.linalg.norm(axis)
    c, s = np.cos(np.radians(degrees)), np.sin(np.radians(degrees))
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) * c + s * k + (1 - c) * np.outer((x, y, z), (x, y, z))


@dataclass
class Shape:
    points: np.ndarray              # n x 3
    tris: np.ndarray                # m x 3, counter clockwise from outside
    colors: list = field(default_factory=list)
    joint: str = "root"
    light: np.ndarray = None        # what each point sees of the sky
    low: float = 0.55               # that of a point which looks down
    material: str = CLAY
    uvs: np.ndarray = None          # instead of a colour

    def paint(self, color):
        """One colour, or a function from a point to its colour"""
        if callable(color):
            self.colors = [color(p) for p in self.points]
        else:
            self.colors = [color] * len(self.points)
        return self

    def on(self, joint):
        self.joint = joint
        return self

    def move(self, x=0.0, y=0.0, z=0.0):
        self.points = self.points + np.array([x, y, z])
        return self

    def turn(self, axis, degrees):
        self.points = self.points @ rotation(axis, degrees).T
        return self

    def scale(self, x, y=None, z=None):
        y, z = x if y is None else y, x if z is None else z
        self.points = self.points * np.array([x, y, z])
        return self

    def bend(self, function):
        self.points = np.array([function(*p) for p in self.points])
        return self

    def of(self, material):
        self.material = material
        return self

    def shade(self, low):
        self.low = low
        return self

    def normals(self):
        a, b, c = (self.points[self.tris[:, i]] for i in range(3))
        face = np.cross(b - a, c - a)
        normals = np.zeros_like(self.points)
        for i in range(3):
            np.add.at(normals, self.tris[:, i], face)
        length = np.linalg.norm(normals, axis=1, keepdims=True)
        return normals / np.maximum(length, 1e-9)

    def sky(self):
        if self.light is not None:
            return self.light
        # what the player sees of a thing is lighter, or its face would be
        # dark whenever the sun is behind it
        up = self.normals()[:, 2] * 0.5 + 0.5
        front = np.clip(self.normals() @ TO_CAMERA, 0.0, 1.0)
        return self.low + (1.0 - self.low) * (0.55 * up + 0.45 * front)


def lathe(profile, sides=20):
    """Turn a line of (radius, z) from the bottom to the top around z"""
    points, tris = [], []
    for radius, z in profile:
        for i in range(sides):
            a = 2 * np.pi * i / sides
            points.append((radius * np.cos(a), radius * np.sin(a), z))

    for ring in range(len(profile) - 1):
        for i in range(sides):
            a, b = ring * sides + i, ring * sides + (i + 1) % sides
            c, d = a + sides, b + sides
            if profile[ring][0] > 1e-6:
                tris.append((a, b, d))
            if profile[ring + 1][0] > 1e-6:
                tris.append((a, d, c))
    return weld(Shape(np.array(points), np.array(tris)))


def weld(shape):
    """Points at the same place become one, or normals would have a seam"""
    keys = {}
    index = []
    for p in shape.points:
        index.append(keys.setdefault(tuple(np.round(p, 5)), len(keys)))

    shape.points = np.array(list(keys))
    tris = np.array(index)[shape.tris]
    shape.tris = np.array(
        [t for t in tris if len({t[0], t[1], t[2]}) == 3])
    return shape


def ball(radius=1.0, sides=20, rings=12):
    angles = np.linspace(-np.pi / 2, np.pi / 2, rings + 1)
    return lathe([(radius * max(np.cos(a), 0.0) if 0 < i < rings else 0.0,
        radius * np.sin(a)) for i, a in enumerate(angles)], sides)


def dome(radius, height, lip=0.12, sides=20, rings=7):
    """The cap of a mushroom, closed below"""
    profile = [(0.0, lip), (radius * 0.72, lip * 0.5), (radius * 0.94, 0.0)]
    for a in np.linspace(0.12, np.pi / 2, rings):
        profile.append((radius * np.cos(a), height * np.sin(a)))
    profile[-1] = (0.0, height)
    return lathe(profile, sides)


def tube(line, radius, sides=10):
    """Along a line of points, closed at both ends. The radius may be a list"""
    line = np.array(line, float)
    radii = np.broadcast_to(radius, len(line)).astype(float)
    points, tris = [], []

    for i, p in enumerate(line):
        ahead = line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]
        ahead /= np.linalg.norm(ahead)
        side = np.cross(ahead, (0, 1, 0) if abs(ahead[1]) < 0.9 else (1, 0, 0))
        side /= np.linalg.norm(side)
        other = np.cross(ahead, side)
        for k in range(sides):
            a = 2 * np.pi * k / sides
            points.append(p + radii[i] * (np.cos(a) * side + np.sin(a) * other))

    for i in range(len(line) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            c, d = a + sides, b + sides
            tris += [(a, b, d), (a, d, c)]

    for end, order in ((0, -1), (len(line) - 1, 1)):
        middle = len(points)
        towards = line[end] - line[end - 1] if end else line[0] - line[1]
        towards /= np.linalg.norm(towards)
        points.append(line[end] + towards * radii[end] * 0.6)
        for k in range(sides):
            a, b = end * sides + k, end * sides + (k + 1) % sides
            tris.append((a, b, middle)[::order])
    return Shape(np.array(points), np.array(tris))


def card(radius, material, axis="z"):
    """A flat square with a whole picture on it, that looks along an axis"""
    corners = np.array([(-1, -1), (1, -1), (1, 1), (-1, 1)], float)
    flat = np.zeros((4, 1))
    points = np.hstack([corners, flat] if axis == "z" else [flat, corners])
    return Shape(points * radius, np.array([(0, 1, 2), (0, 2, 3)]),
        material=material, uvs=corners * 0.5 + 0.5)


def petal(length, width, thickness=0.05, cup=0.06):
    """From the origin along x, flat side up"""
    shape = ball(1.0, 12, 6)
    x, y, z = shape.points.T
    spread = 0.55 + 0.45 * (x * 0.5 + 0.5)
    shape.points = np.stack([
        (x * 0.5 + 0.5) * length,
        y * width * 0.5 * spread,
        z * thickness * 0.5 + cup * (x * 0.5 + 0.5) ** 2,
    ], axis=1)
    return shape


def lumps(shape, amount, seed, waves=2.6):
    """Push the surface in and out a little, so nothing looks turned"""
    random = np.random.default_rng(seed)
    push = np.zeros(len(shape.points))
    size = np.abs(shape.points).max()
    for _ in range(6):
        k = random.normal(size=3)
        k *= waves / np.linalg.norm(k)
        push += np.sin(shape.points / size @ k * 2 + random.uniform(0, 6.28))
    shape.points = shape.points * (1 + amount * push[:, None] / 6)
    return shape


class Model:
    """Shapes on a skeleton whose joints all point the same way"""

    def __init__(self, name, joints):
        self.name = name
        self.joints = {"root": (None, (0.0, 0.0, 0.0)), **joints}
        self.shapes = []
        self.hulls = []

    def add(self, *shapes):
        self.shapes += shapes
        return self

    def casts(self, *shapes):
        """What throws the shadow. It lies inside of what is seen, so that a
        round thing has no steps where its own shadow begins"""
        self.hulls += [shape.of(SHADOW) for shape in shapes]
        return self

    def triangles(self):
        return sum(len(s.tris) for s in self.shapes + self.hulls)

    def write(self, folder):
        meshes = {}
        for shape in self.shapes + self.hulls:
            meshes.setdefault(shape.material, []).append(shape)

        names = list(self.joints)
        out = ["MD5Version 10", 'commandline "samples/dapple/make"', "",
            f"numJoints {len(names)}", f"numMeshes {len(meshes)}", "",
            "joints {"]
        for name, (parent, at) in self.joints.items():
            place = " ".join(f"{v * CELL:.4f}" for v in at)
            index = -1 if parent is None else names.index(parent)
            out.append(f'\t"{name}"\t{index} ( {place} ) ( 0 0 0 )')
        out.append("}")

        for material, shapes in meshes.items():
            out += self._mesh(material, shapes, names)

        path = folder / f"{self.name}.md5mesh"
        path.write_text("\n".join(out) + "\n")

    @staticmethod
    def _uvs(shape):
        if shape.uvs is not None:
            return shape.uvs
        colors = shape.colors or ["white"] * len(shape.points)
        return [(palette.u(color), 1.0 - np.clip(light, 0.02, 0.98))
            for color, light in zip(colors, shape.sky())]

    def _mesh(self, material, shapes, names):
        verts, tris, weights = [], [], []
        for shape in shapes:
            first = len(verts)
            joint = names.index(shape.joint)
            origin = np.array(self.joints[shape.joint][1])
            for point, (u, v) in zip(shape.points, self._uvs(shape)):
                offset = (point - origin) * CELL
                number = len(verts)
                verts.append(
                    f"\tvert {number} ( {u:.5f} {v:.4f} ) {number} 1")
                weights.append(f"\tweight {number} {joint} 1 ( "
                    + " ".join(f"{v:.4f}" for v in offset) + " )")

            # the engine wants the front clockwise
            for a, b, c in shape.tris:
                tris.append(f"\ttri {len(tris)} "
                    f"{first + a} {first + c} {first + b}")

        return ["", "mesh {", f'\tshader "{material}"',
            f"\tnumverts {len(verts)}", *verts,
            f"\tnumtris {len(tris)}", *tris,
            f"\tnumweights {len(weights)}", *weights, "}"]
