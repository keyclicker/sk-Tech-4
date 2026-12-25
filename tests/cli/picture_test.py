#!/usr/bin/env python3
"""Look at assets: `asset picture` and `asset sheet`, on content of our own.

    picture_test.py <sk4> [unittest arguments]
"""

import json
import shutil
import struct
import unittest
import zlib
from pathlib import Path

from harness import DONE, FAILED, SK4, Sk4Test

STUDIO = Path(__file__).resolve().parent.parent / "editor/studio"

# no GPU, or a build without the program that draws
NO_GRAPHICS = "no-gpu", "not-supported"


def read_png(path):
    """The rows of a PNG, each with a tuple for every pixel."""
    data = Path(path).read_bytes()
    chunks = {}
    at = 8
    while at < len(data):
        length, kind = struct.unpack_from(">I4s", data, at)
        chunks.setdefault(kind, bytearray()).extend(
            data[at + 8:at + 8 + length])
        at += length + 12

    width, height, _, color = struct.unpack_from(">IIBB", chunks[b"IHDR"])
    size = {2: 3, 6: 4}[color]
    raw = zlib.decompress(chunks[b"IDAT"])

    rows = []
    above = bytearray(width * size)
    for y in range(height):
        start = y * (width * size + 1)
        row = bytearray(raw[start + 1:start + 1 + width * size])
        for i, _ in enumerate(row):
            left = row[i - size] if i >= size else 0
            up = above[i]
            corner = above[i - size] if i >= size else 0
            guess = left + up - corner
            row[i] = (row[i] + (
                0, left, up, (left + up) // 2,
                min((left, up, corner), key=lambda x: abs(guess - x))
            )[raw[start]]) & 255
        above = row
        rows.append([tuple(row[x:x + 3]) for x in range(0, len(row), size)])
    return rows


def average(rows):
    pixels = [pixel for row in rows for pixel in row]
    return [sum(channel) / len(pixels) for channel in zip(*pixels)]


class AssetTest(Sk4Test):
    """Each test has a project of its own, a copy of the studio."""

    def setUp(self):
        super().setUp()
        self.project = self.folder / "studio"
        shutil.copytree(STUDIO, self.project)

        # a sanitizer would blame us for what the driver of a GPU forgets
        self.environment.setdefault("ASAN_OPTIONS", "detect_leaks=0")

    def draw(self, *arguments):
        """The result, or a skipped test on a machine that can't draw."""
        run = self.start("--project", self.project, "asset", *arguments)
        answer = json.loads(run.stdout)
        if answer.get("error", {}).get("code") in NO_GRAPHICS:
            self.skipTest(answer["error"]["message"])
        self.assertTrue(answer["ok"], run.stdout + run.stderr)
        return answer["result"]

    def picture(self, *arguments):
        return self.draw("picture", *arguments, "--size", "64")

    def fail_with(self, code, *arguments, **options):
        error = self.error(FAILED, "--project", self.project, "asset",
                           *arguments, **options)
        self.assertEqual(error["code"], code)
        return error


class PictureTest(AssetTest):
    def test_material(self):
        floor = self.picture("material", "textures/studio/floor")
        self.assertEqual((floor["width"], floor["height"]), (64, 64))
        self.assertEqual(floor["surface"], "stone")
        self.assertEqual(floor["look"], "opaque")
        self.assertEqual(floor["size"], [64, 64])
        self.assertTrue(Path(floor["file"]).is_relative_to(
            self.project / ".sk4/previews"))

        # there is something to see, and no two are the same
        door = self.picture("material", "textures/studio/door")
        rows = read_png(floor["file"])
        self.assertGreater(len({pixel for row in rows for pixel in row}), 50)
        self.assertNotEqual(rows, read_png(door["file"]))

    def test_light(self):
        """What a light throws is bright in the middle."""
        (self.project / "studio/materials/light.mtr").write_text(
            "lights/studio {\n\tlightFalloffImage _noFalloff\n"
            "\t{\n\t\tmap _quadratic\n\t}\n}\n")

        light = self.picture("material", "lights/studio")
        self.assertEqual(light["look"], "light")
        self.assertNotIn("size", light)

        rows = read_png(light["file"])
        self.assertGreater(min(rows[32][32]), 60)
        self.assertLess(max(rows[4][4]), 30)

    def test_model(self):
        figure = self.picture("model", "figure")
        self.assertEqual(figure["triangles"], 48)
        self.assertGreater(figure["size"][2], 40)

        walk = self.picture("model", "figure", "--animation", "walk",
                            "--time", "0.2")
        self.assertNotEqual(figure["bounds"], walk["bounds"])

        plain = self.picture("model", "models/figure/figure.md5mesh")
        self.assertEqual(plain["bounds"], figure["bounds"])

        still = self.picture("model", "models/normals.ase")
        self.assertGreater(still["triangles"], 0)

    def test_others(self):
        door = self.picture("entityDef", "studio_door")
        self.assertTrue(door["marker"])
        red, green, blue = average(read_png(door["file"]))
        self.assertGreater(blue, red + 20)

        smoke = self.picture("particle", "test_smoke")
        self.assertNotIn("triangles", smoke)
        later = self.picture("particle", "test_smoke", "--time", "1.5")
        self.assertNotEqual(smoke["bounds"], later["bounds"])

    def test_wrong(self):
        self.fail_with("not-found", "picture", "material", "textures/nowhere")
        self.fail_with("not-found", "picture", "model", "figure", "--skin",
                       "nowhere")
        error = self.fail_with("not-found", "picture", "model", "figure",
                               "--animation", "fly")
        self.assertIn("idle, walk, af_pose", error["hint"])
        self.fail_with("not-found", "sheet", "material", "nowhere/*")

    def test_cache(self):
        """A picture is drawn once, and again after a change."""
        floor = "material", "textures/studio/floor"
        first = self.picture(*floor)
        self.assertFalse(first["cached"])
        again = self.picture(*floor)
        self.assertEqual(again, first | {"cached": True})

        textures = self.project / "studio/textures/studio"
        shutil.copyfile(textures / "door.jpg", textures / "floor.jpg")
        changed = self.picture(*floor)
        self.assertFalse(changed["cached"])
        self.assertNotEqual(read_png(changed["file"]),
                            read_png(first["file"]))

        # it doesn't matter where else it goes
        copy = self.folder / "copy.png"
        self.assertTrue(self.picture(*floor, "--path", copy)["cached"])
        self.assertEqual(copy.read_bytes(),
                         Path(changed["file"]).read_bytes())
        self.assertEqual(
            {path.suffix for path in copy.parent.glob("**/previews/*")},
            {".png", ".json"})

    def test_batch(self):
        """The program that draws sees what the lines before have changed."""
        picture = {"operation": "asset.picture", "parameters": {
            "type": "material", "name": "textures/studio/new", "size": 64}}

        def text(image):
            return "{\n\tdiffusemap textures/studio/" + image + ".jpg\n}"

        lines = [
            {"operation": "asset.picture", "parameters": {
                "type": "material", "name": "textures/studio/floor"}},
            {"operation": "decl.create", "parameters": {
                "type": "material", "name": "textures/studio/new",
                "text": text("floor")}},
            picture,
            {"operation": "decl.set", "parameters": {
                "type": "material", "name": "textures/studio/new",
                "text": text("door")}},
            picture,
        ]
        run = self.start("--project", self.project, "batch",
                         text="\n".join(map(json.dumps, lines)))
        answers = [json.loads(line) for line in run.stdout.splitlines()]
        if answers[0].get("error", {}).get("code") in NO_GRAPHICS:
            self.skipTest(answers[0]["error"]["message"])

        self.assertEqual(run.returncode, DONE, run.stdout)
        before, after = (read_png(answers[i]["result"]["file"])
                         for i in (2, 4))
        self.assertNotEqual(before, after)

    def test_sheet(self):
        """A page has what can be seen, and the numbers beside it."""
        materials = self.project / "studio/materials/studio.mtr"
        materials.write_text(
            "textures/studio/broken {\n\tdiffusemap textures/nowhere.tga\n}\n"
            + materials.read_text())

        options = "--size", "64", "--columns", "2"
        sheet = self.draw("sheet", "material", "textures/studio/*", *options)
        self.assertEqual((sheet["total"], sheet["skipped"]), (4, 1))
        self.assertNotIn("next", sheet)
        self.assertEqual([asset["name"] for asset in sheet["assets"]],
                         [f"textures/studio/{name}"
                          for name in ("panel", "floor", "door")])
        self.assertEqual(sheet["width"], 8 + 2 * (64 + 8))
        rows = read_png(sheet["file"])
        self.assertEqual((len(rows[0]), len(rows)),
                         (sheet["width"], sheet["height"]))

        page = self.draw("sheet", "material", "textures/studio/*", *options,
                         "--limit", "1")
        self.assertEqual(page["next"], 2)
        rest = self.draw("sheet", "material", "textures/studio/*", *options,
                         "--offset", "2")
        self.assertEqual([asset["name"] for asset in rest["assets"]],
                         ["textures/studio/floor", "textures/studio/door"])

        self.fail_with("not-found", "sheet", "material",
                       "textures/studio/broken")

    def test_no_project(self):
        floor = "asset", "picture", "material", "textures/test/floor"
        self.assertEqual(self.error(FAILED, *floor)["code"], "no-project")

        # drawn, but nothing stays except for the picture
        self.draw("picture", "material", "textures/studio/floor")
        folder = self.folder / "pictures"
        self.result(*floor, "--path", folder / "floor.png")
        self.assertEqual([path.name for path in folder.iterdir()],
                         ["floor.png"])


class NoPictureTest(AssetTest):
    """Whatever goes wrong with a GPU is an answer."""

    def test_no_gpu(self):
        self.picture("material", "textures/studio/floor")

        self.environment |= {
            name: "/nowhere"
            for name in ("VK_DRIVER_FILES", "VK_ICD_FILENAMES")}
        self.environment["WGPU_BACKEND"] = "vulkan"
        self.fail_with("no-gpu", "picture", "material",
                       "textures/studio/door")

    def test_crash(self):
        """A driver that takes the program with it."""
        programs = self.folder / "programs"
        programs.mkdir()
        sk4 = programs / "sk4"
        try:
            sk4.hardlink_to(SK4)
        except OSError:
            shutil.copy(SK4, sk4)

        def fail(script):
            program = programs / "sktech4-preview"
            program.write_text("#!/bin/sh\n" + script)
            program.chmod(0o755)
            return self.fail_with("preview-failed", "picture", "material",
                                  "textures/studio/floor", sk4=sk4)

        error = fail("echo 'ERROR: lost the device'\nkill -SEGV $$\n")
        self.assertIn("the preview crashed", error["message"])
        self.assertIn("lost the device", error["message"])
        self.assertIn("lost the device",
                      Path(error["details"]["log"]).read_text())
        fail("exit 0\n")


if __name__ == "__main__":
    unittest.main()
