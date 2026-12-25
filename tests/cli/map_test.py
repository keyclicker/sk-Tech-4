#!/usr/bin/env python3
"""Look at maps and change them with sk4.

    map_test.py <sk4> [unittest arguments]
"""

import json
import re
import struct
import unittest

from harness import CALLED_WRONG, DONE, FAILED, DemoTest, Sk4Test


class MapTest(Sk4Test):
    def map_file(self, project, name):
        return project / "my_project/maps" / name

    def test_entities(self):
        project = self.create()

        def entity(verb, *arguments, **options):
            return self.result("entity", verb, "rooms", *arguments,
                               cwd=project, **options)

        def find(*filters):
            found = entity("find", *filters)
            return found["total"], [one["entity"] for one in found["entities"]]

        total, everything = find("--limit", "0")
        self.assertEqual(len(everything), total)
        self.assertEqual(everything[0], "#0")
        self.assertEqual(find("--limit", "2"), (total, everything[:2]))
        lights, _ = find("--class", "LIGHT*")
        self.assertGreater(lights, 0)

        # a name of its own, then of ours
        lamp = entity("create", "light", "origin=0 0 64", "text=a=b")
        self.assertEqual(lamp["origin"], [0, 0, 64])
        self.assertRegex(lamp["entity"], r"light_\d+")
        entity("create", "target_null", "name=exit", f"target0={lamp['entity']}")

        renamed = entity("set", lamp["entity"], "name=lamp", "_color=1 0 0")
        self.assertEqual((renamed["references"], renamed["kept"]), (1, []))
        shown = entity("get", "lamp")
        self.assertEqual(shown["keys"], {
            "classname": "light", "name": "lamp", "origin": "0 0 64",
            "text": "a=b", "_color": "1 0 0"})
        self.assertEqual(shown["targetedBy"],
                         [{"entity": "exit", "key": "target0"}])
        self.assertEqual(entity("get", "exit")["targets"],
                         [{"key": "target0", "entity": "lamp"}])

        entity("unset", "lamp", "text", "_color")
        self.assertNotIn("text", entity("get", "lamp")["keys"])

        # copies name each other
        copies = entity("duplicate", "exit", "lamp", "--by", "0 0 16")
        lamp, goal = copies["entities"]
        self.assertEqual((lamp["copyOf"], lamp["origin"]),
                         ("lamp", [0, 0, 80]))
        self.assertEqual(entity("get", goal["entity"])["targets"][0]["entity"],
                         lamp["entity"])

        moved = entity("move", "lamp", "--by", "8,0,0")["entities"]
        self.assertEqual(moved[0]["origin"], [8, 0, 64])
        moved = entity("rotate", "lamp", "--degrees", "90", "--about", "0 0 0")
        self.assertEqual(moved["entities"][0]["origin"], [0, 8, 64])
        moved = entity("scale", "lamp", "--factors", "1 -1 1", "--about",
                       "0 0 0")
        self.assertEqual(moved["entities"][0]["origin"], [0, -8, 64])

        deleted = entity("delete", "lamp")
        self.assertEqual((deleted["deleted"], deleted["deadTargets"]),
                         (1, [{"entity": "exit", "key": "target0"}]))
        check = self.result("map", "check", "rooms", cwd=project)
        self.assertEqual(check["errors"], 0)
        self.assertIn(("warning", "dead-target", "exit"),
                      [(one["severity"], one["code"], one["entity"])
                       for one in check["findings"]])

    def test_entity_errors(self):
        project = self.create()
        self.result("map", "create", "a", cwd=project)
        before = self.map_file(project, "a.map").read_bytes()

        for exit, code, *call in (
            (FAILED, "not-found", "entity", "get", "nix", "#0"),
            (FAILED, "not-found", "entity", "get", "a", "nix"),
            (FAILED, "not-found", "entity", "get", "a", "#1"),
            (FAILED, "already-exists", "map", "create", "maps/a.map"),
            (CALLED_WRONG, "invalid-parameter", "map", "info", "../a"),
            (CALLED_WRONG, "invalid-parameter", "entity", "get", "a"),
            (CALLED_WRONG, "invalid-parameter", "entity", "set", "a", "#0"),
            (CALLED_WRONG, "invalid-parameter", "entity", "set", "a", "#0",
             "message"),
            (CALLED_WRONG, "invalid-parameter", "entity", "set", "a", "#0",
             "b=1", "b=2"),
            (CALLED_WRONG, "invalid-parameter", "entity", "delete", "a", "#0"),
            (CALLED_WRONG, "invalid-parameter", "entity", "find", "a",
             "--limit", "1.5"),
            # the first key is taken back with the second
            (CALLED_WRONG, "invalid-parameter", "entity", "set", "a", "#0",
             "message=hello", "origin=here"),
        ):
            with self.subTest(call):
                error = self.error(exit, *call, cwd=project)
                self.assertEqual(error["code"], code)
        self.assertEqual(self.map_file(project, "a.map").read_bytes(), before)

        # a class can come later
        answer = self.answer("entity", "create", "a", "lihgt", cwd=project)
        self.assertIn("lihgt", answer["warnings"][0]["message"])
        check = self.result("map", "check", "a", cwd=project)
        self.assertEqual([one["code"] for one in check["findings"]],
                         ["unknown-class"])

        # what has the value of a key comes with it
        found = self.result("entity", "find", "a", "--key", "name",
                            cwd=project)["entities"]
        self.assertEqual([one["value"] for one in found], ["lihgt_1"])

        # so can a material
        self.result("brush", "create", "a", "--min", "0 0 0", "--max", "8 8 8",
                    "--material", "mine/wall", cwd=project)
        missing = self.result("map", "check", "a", cwd=project)["findings"][0]
        self.assertEqual((missing["code"], missing["severity"]),
                         ("no-material", "warning"))
        self.result("decl", "create", "material", "mine/wall", "{ }",
                    cwd=project)
        check = self.result("map", "check", "a", cwd=project)
        self.assertEqual([one["code"] for one in check["findings"]],
                         ["unknown-class"])

        # an address is a number if the name is there twice
        twice = "".join('{\n"classname" "light"\n"name" "twin"\n}\n'
                        for _ in range(2))
        self.map_file(project, "a.map").write_bytes(before + twice.encode())
        error = self.error(FAILED, "entity", "get", "a", "twin", cwd=project)
        self.assertEqual(error["code"], "ambiguous")
        found = self.result("entity", "find", "a", "--name", "twin",
                            cwd=project)["entities"]
        self.assertEqual([one["entity"] for one in found], ["#1", "#2"])

    def test_missing_assets(self):
        """Files that a map or its materials use and that aren't there."""
        project = self.create()

        def call(*arguments):
            return self.result(*arguments, cwd=project)

        call("map", "create", "a")
        call("decl", "create", "material", "mine/wall",
             "{ diffusemap textures/mine/wall.tga "
             "bumpmap textures/mine/wall_local.tga }")
        for low in "0 0 0", "16 0 0":
            call("brush", "create", "a", "mine/wall", "--min", low, "--max",
                 "32 32 32")
        call("entity", "create", "a", "test_scripted", "name=box",
             "model=models/mine/box.ase")

        # brushes are the model of their entity
        call("entity", "create", "a", "test_mover", "name=lift", "model=lift")
        call("brush", "create", "a", "textures/test/wall", "--min", "0 0 0",
             "--max", "8 8 8", "--entity", "lift")

        check = call("map", "check", "a")
        self.assertEqual((check["errors"], check["warnings"]), (0, 2))
        model, wall = check["findings"]
        self.assertEqual((model["code"], model["entity"]),
                         ("missing-asset", "box"))
        self.assertIn("models/mine/box.ase", model["message"])
        self.assertEqual((wall["code"], wall["entity"]),
                         ("missing-asset", "#0"))
        self.assertIn('"textures/mine/wall", "textures/mine/wall_local"',
                      wall["message"])

    def test_texture_size(self):
        """Two texels of the image are a unit, on a new brush and patch."""
        project = self.create()

        def call(*arguments):
            return self.result(*arguments, cwd=project)

        def image(name, width, height):
            path = project / "my_project/textures/mine" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            header = struct.pack("<3B9x2H2B", 0, 0, 2, width, height, 24, 0)
            path.write_bytes(header + bytes(width * height * 3))

        def sizes(material):
            brush = call("brush", "create", "a", material,
                         "--min", "0 0 0", "--max", "32 32 32")["brush"]
            side = call("brush", "get", "a", "#0", str(brush))["sides"][0]
            return 1 / side["texture"][0][0], 1 / side["texture"][1][1]

        image("wide.tga", 256, 32)
        image("small.tga", 16, 64)
        call("map", "create", "a")
        call("decl", "create", "material", "mine/plain",
             "{ bumpmap _flat diffusemap textures/mine/wide.tga }")
        call("decl", "create", "material", "mine/shown",
             "{ diffusemap textures/mine/wide.tga "
             "qer_editorimage textures/mine/small.tga }")

        self.assertEqual(sizes("mine/plain"), (128, 16))
        self.assertEqual(sizes("textures/mine/wide"), (128, 16))
        self.assertEqual(sizes("mine/shown"), (8, 32))
        self.assertEqual(sizes("textures/test/wall"), (64, 64))
        self.assertEqual(sizes("nobody/knows"), (64, 64))

        points = [point for x in (0, 64, 128) for z in (0, 8, 16)
                  for point in ("--points", f"{x} 0 {z}")]
        patch = call("patch", "create", "a", "mine/plain", "--columns", "3",
                     *points)["patch"]
        shown = call("patch", "get", "a", "#0", str(patch))
        self.assertEqual(shown["texture"][-2:], [1, -1])

    def test_only_what_changed(self):
        """A map of the game keeps every other line."""
        project = self.create()
        before = (self.data / "base/maps/rooms.map").read_bytes()
        total = self.result("entity", "find", "rooms", cwd=project)["total"]

        self.result("entity", "set", "rooms", f"#{total - 1}", "new=key",
                    cwd=project)
        after = self.map_file(project, "rooms.map").read_bytes()
        self.assertEqual(after.replace(b'"new" "key"\n', b"", 1), before)

        self.result("entity", "unset", "rooms", f"#{total - 1}", "new",
                    cwd=project)
        self.assertEqual(self.map_file(project, "rooms.map").read_bytes(),
                         before)

    def test_brushes(self):
        project = self.create()
        wall = "textures/test/wall"

        def call(noun, verb, *arguments):
            return self.result(noun, verb, "a", *arguments, cwd=project)

        def bounds(result):
            return result["bounds"]["min"], result["bounds"]["max"]

        call("map", "create")
        call("entity", "create", "test_mover", "name=door", "origin=100 0 0")
        call("brush", "create", wall, "--min", "0 0 0", "--max", "64 64 8")

        # places are in the world, whatever the entity
        door = call("brush", "create", wall, "--entity", "door",
                    "--min", "100 0 0", "--max", "108 64 64")
        self.assertEqual((door["entity"], door["brush"]), ("door", 0))
        self.assertEqual(bounds(door), ([100, 0, 0], [108, 64, 64]))
        top = call("brush", "get", "door", "0")["sides"][1]
        self.assertEqual((top["normal"], top["distance"]), ([0, 0, 1], 64))
        self.assertEqual(sorted(top["points"])[0], [100, 0, 64])

        ramp = call("brush", "create", wall, *(
            argument for point in ("0 0 0", "64 0 0", "0 64 0", "64 64 0",
                                   "64 0 32", "64 64 32")
            for argument in ("--points", point)))
        self.assertEqual(bounds(ramp), ([0, 0, 0], [64, 64, 32]))

        moved, = call("brush", "move", "door", "0", "--by", "0 0 8")["brushes"]
        self.assertEqual(bounds(moved), ([100, 0, 8], [108, 64, 72]))
        copy, = call("brush", "duplicate", "door", "0",
                     "--by", "0 0 100")["brushes"]
        self.assertEqual(copy["brush"], 1)
        self.assertEqual(bounds(copy), ([100, 0, 108], [108, 64, 172]))
        call("brush", "delete", "door", "1")

        call("brush", "rotate", "#0", "0", "1", "--degrees", "90")
        call("brush", "scale", "#0", "1", "--factors", "1 1 2",
             "--lockTextures=false")

        call("brush", "set", "#0", "1", "--material", "textures/test/floor",
             "--texture", "1 0 0", "--texture", "0 1 0", "--sides", "0")
        side = call("brush", "get", "#0", "1")["sides"][0]
        self.assertEqual((side["material"], side["texture"]),
                         ("textures/test/floor", [[1, 0, 0], [0, 1, 0]]))
        found = call("brush", "find", "--material", "*floor")
        self.assertEqual([(one["entity"], one["brush"])
                          for one in found["brushes"]], [("#0", 1)])

        # a patch is one of them, and what is shown makes another
        points = [[8 * (i // 3), 0, 8 * (i % 3)] for i in range(9)]
        json_call = json.dumps({
            "map": "a", "material": wall, "columns": 3, "points": points})
        patch = self.result("patch", "create", "--json", json_call,
                            cwd=project)
        self.assertEqual(patch["patch"], 2)
        shown = call("patch", "get", "#0", "2")
        self.assertEqual((shown["points"], shown["rows"]), (points, 3))
        self.assertEqual(shown["texture"][-2:], [0.25, -0.25])

        given = call("brush", "assign", "#0", "1", "2", "--to", "door")
        self.assertEqual([one["brush"] for one in given["brushes"]], [1, 2])
        self.assertEqual(given["brushes"][1]["bounds"], patch["bounds"])
        self.assertEqual(call("brush", "delete", "door", "0", "1")["left"], 1)

        # a new brush can have its texture at once
        texture = [[0.0078125, 0, 0.5], [0, 0.0078125, 0]]
        rows = [part for row in texture
                for part in ("--texture", " ".join(map(str, row)))]
        call("brush", "create", wall, "--min", "0 0 0", "--max", "8 8 8",
             *rows, "--entity", "door")
        sides = call("brush", "get", "door", "1")["sides"]
        self.assertEqual([side["texture"] for side in sides], [texture] * 6)
        call("brush", "delete", "door", "1")

        for code, *arguments in (
            ("invalid-parameter", "brush", "create", "a", wall),
            ("invalid-parameter", "brush", "create", "a", wall,
             "--min", "0 0 0", "--max", "1 1 1", "--texture", "1 0 0"),
            ("invalid-parameter", "brush", "create", "a", wall,
             "--min", "0 0 0", "--max", "0 1 1"),
            ("invalid-parameter", "brush", "create", "a", wall,
             "--points", "0 0 0", "--points", "1 1 1"),
            ("invalid-parameter", "brush", "get", "a", "door", "0"),
            ("invalid-parameter", "brush", "set", "a", "#0", "0"),
            ("invalid-parameter", "brush", "scale", "a", "#0", "0",
             "--factors", "0 1 1"),
            ("invalid-parameter", "brush", "rotate", "a", "#0", "0",
             "--degrees", "1", "--axis", "0 0 0"),
            ("invalid-parameter", "patch", "get", "a", "#0", "0"),
            ("invalid-parameter", "patch", "create", "a", wall, "--columns",
             "2", "--points", "0 0 0"),
        ):
            with self.subTest(arguments):
                error = self.error(CALLED_WRONG, *arguments, cwd=project)
                self.assertEqual(error["code"], code)
        for verb in "move", "duplicate":
            self.error(FAILED, "brush", verb, "a", "#0", "9", "--by", "1 1 1",
                       cwd=project)

        info = call("map", "info")
        self.assertEqual((info["entities"], info["brushes"], info["patches"]),
                         (2, 1, 1))
        self.assertEqual(call("map", "check")["findings"], [])

    def test_textures(self):
        """What lies on sides and patches, on the unedited rest nothing."""
        project = self.create()
        wall = "textures/test/wall"

        def call(noun, verb, *arguments):
            return self.result(noun, verb, "a", *arguments, cwd=project)

        def texture(verb, *arguments):
            return call("texture", verb, "#0", *arguments)

        def side(number, brush=0):
            return call("brush", "get", "#0", str(brush))["sides"][number]

        def numbers(shown):
            """Of each corner of a side whose normal is along z."""
            return [[row[0] * x_axis + row[1] * y_axis + row[2]
                     for row in shown["texture"]]
                    for x, y, _ in shown["points"]
                    for x_axis, y_axis in [(y, x)]]

        def path():
            return self.map_file(project, "a.map")

        call("map", "create")
        call("brush", "create", wall, "--min", "0 0 0", "--max", "128 64 64")
        plain = {"horizontal": 1, "vertical": 1, "degrees": 0, "right": 0,
                 "up": 0}
        self.assertEqual(side(1)["layout"], plain)
        before = path().read_bytes()

        # what is set is what one sees, and the rest stays
        texture("set", "0", "--sides", "1", "--right", "5", "--degrees", "30",
                "--horizontal", "-2", "--up", "7")
        self.assertEqual(side(1)["layout"], {
            "horizontal": -2, "vertical": 1, "degrees": 30, "right": 5,
            "up": 7})
        self.assertEqual(side(0)["layout"], plain)
        self.assertEqual(
            sum(a != b for a, b in zip(before.splitlines(),
                                       path().read_bytes().splitlines())), 1)

        texture("reset", "0", "--sides", "1")
        self.assertEqual(path().read_bytes(), before)

        both = "--sides", "1", "--sides", "4"
        texture("move", "0", *both, "--right", "8", "--up", "-4")
        for number in 1, 4:
            self.assertEqual(side(number)["layout"],
                             plain | {"right": 8, "up": 60})
        texture("move", "0", *both, "--right", "-8", "--up", "4")
        self.assertEqual(path().read_bytes(), before)

        # four quarters are nothing, and half a turn is a mirror both ways
        texture("rotate", "0", "--degrees", "90")
        texture("rotate", "0", "--degrees", "90")
        self.assertEqual(side(1)["layout"], plain | {"degrees": 180})
        texture("scale", "0", "--horizontal", "-1", "--vertical", "-1")
        self.assertEqual(path().read_bytes(), before)

        texture("scale", "0", "--vertical", "2")
        self.assertEqual(side(2)["layout"]["vertical"], 2)

        texture("fit", "0", "--horizontal", "2", "--vertical", "3")
        corners = numbers(side(1))
        for axis, times in enumerate((2, 3)):
            on_axis = [corner[axis] for corner in corners]
            self.assertAlmostEqual(min(on_axis), 0, 5)
            self.assertAlmostEqual(max(on_axis), times, 5)

        # over the edge: the front goes on where the top ends
        texture("reset", "0")
        texture("set", "0", "--sides", "1", "--degrees", "90")
        call("brush", "set", "#0", "0", "--sides", "1",
             "--material", "textures/test/floor")
        texture("align", "0", "--sides", "3", "--from", "0", "--fromSide", "1")
        self.assertEqual(side(3)["material"], "textures/test/floor")
        self.assertEqual(side(3)["layout"]["degrees"], 90)

        # patches
        points = [part for x in (0, 64, 128) for z in (0, 8, 16)
                  for part in ("--points", f"{x} 0 {z}")]
        call("patch", "create", wall, "--columns", "3", *points)
        natural = call("patch", "get", "#0", "1")["texture"]
        self.assertEqual(natural[-2:], [2, -0.25])

        def patch_texture():
            return call("patch", "get", "#0", "1")["texture"]

        texture("move", "1", "--right", "32")
        self.assertEqual(patch_texture()[:2], [-0.5, 0])
        texture("fit", "1", "--horizontal", "4")
        self.assertEqual(patch_texture()[:2], [0, 1])
        self.assertEqual(patch_texture()[-2:], [4, 0])
        texture("reset", "1")
        self.assertEqual(patch_texture(), natural)

        before = path().read_bytes()
        for exit, code, *arguments in (
            (FAILED, "not-found", "move", "0", "--sides", "6"),
            (FAILED, "not-found", "align", "0", "--from", "0", "--fromSide",
             "9"),
            (CALLED_WRONG, "invalid-parameter", "align", "0", "--from", "1",
             "--fromSide", "0"),
            (CALLED_WRONG, "invalid-parameter", "move", "1", "--sides", "0"),
            (CALLED_WRONG, "invalid-parameter", "scale", "0", "--vertical",
             "0"),
            (CALLED_WRONG, "invalid-parameter", "fit", "0", "--vertical",
             "-1"),
            (CALLED_WRONG, "invalid-parameter", "set", "0", "--horizontal",
             "0"),
            (FAILED, "not-supported", "set", "1", "--degrees", "0"),
        ):
            with self.subTest(arguments):
                error = self.error(exit, "texture", arguments[0], "a", "#0",
                                   *arguments[1:], cwd=project)
                self.assertEqual(error["code"], code)
        self.assertEqual(path().read_bytes(), before)

    def test_shapes(self):
        """Sides, edges and corners that move, and brushes cut in two."""
        project = self.create()
        wall = "textures/test/wall"

        def call(noun, verb, *arguments):
            return self.result(noun, verb, "a", *arguments, cwd=project)

        def points(*places):
            return [part for place in places for part in ("--points", place)]

        def bounds(result):
            return result["bounds"]["min"], result["bounds"]["max"]

        call("map", "create")
        call("entity", "create", "test_mover", "name=door", "origin=100 0 0")
        call("brush", "create", wall, "--min", "0 0 0", "--max", "64 64 64")
        call("brush", "create", wall, "--entity", "door",
             "--min", "100 0 0", "--max", "108 64 64")

        higher, = call("brush", "reshape", "#0", "0", "--sides", "1",
                       "--by", "0 0 16")["brushes"]
        self.assertEqual(bounds(higher), ([0, 0, 0], [64, 64, 80]))

        # an edge, in the world whatever entity it is
        call("brush", "reshape", "door", "0", "--by", "4 0 0",
             *points("100 0 0", "100 64 0"))
        sides = call("brush", "get", "door", "0")["sides"]
        self.assertEqual(sorted(sides[0]["points"])[0], [104, 0, 0])
        self.assertEqual(len(sides), 6)

        # a brush and a patch that touch move together
        flat = [f"{x} 0 {z}" for x in (0, 32, 64) for z in (80, 90, 100)]
        call("patch", "create", wall, "--columns", "3", *points(*flat))
        call("brush", "reshape", "#0", "0", "1", "--by", "0 -8 0",
             *points("0 0 80"))
        self.assertEqual(call("patch", "get", "#0", "1")["points"][0],
                         [0, -8, 80])
        self.assertEqual(
            len(call("brush", "get", "#0", "0")["sides"]), 7)

        before = self.map_file(project, "a.map").read_bytes()
        for exit, code, *arguments in (
            (CALLED_WRONG, "invalid-parameter", "reshape", "door", "0",
             "--by", "0 0 1"),
            (CALLED_WRONG, "invalid-parameter", "reshape", "door", "0",
             "--by", "0 0 -64", "--sides", "1"),
            (CALLED_WRONG, "invalid-parameter", "reshape", "door", "0",
             "--by", "0 40 40", *points("104 0 0")),
            (FAILED, "not-found", "reshape", "door", "0",
             "--by", "0 1 0", *points("1 2 3")),
            (CALLED_WRONG, "invalid-parameter", "clip", "door", "0",
             "--normal", "0 0 1", "--through", "0 0 64"),
            (CALLED_WRONG, "invalid-parameter", "clip", "door", "0",
             "--normal", "0 0 0", "--through", "0 0 32"),
            (FAILED, "not-supported", "clip", "#0", "1",
             "--normal", "1 0 0", "--through", "32 0 0"),
        ):
            with self.subTest(arguments):
                error = self.error(exit, "brush", arguments[0], "a",
                                   *arguments[1:], cwd=project)
                self.assertEqual(error["code"], code)
        self.assertEqual(self.map_file(project, "a.map").read_bytes(), before)

        def clip(*arguments):
            return call("brush", "clip", "door", "0", "--normal", "0 0 1",
                        *arguments)["brushes"]

        lower, upper = clip("--through", "0 0 32")
        self.assertEqual((lower["brush"], upper["brush"]), (0, 1))
        self.assertEqual((lower["bounds"]["max"][2], upper["bounds"]["min"][2]),
                         (32, 32))
        self.assertEqual(lower["materials"], [wall])

        upper, = clip("--through", "0 0 16", "--keep", "front",
                      "--material", "textures/common/caulk")
        self.assertEqual((upper["bounds"]["min"][2], upper["bounds"]["max"][2]),
                         (16, 32))
        self.assertIn("textures/common/caulk", upper["materials"])
        self.assertEqual(call("map", "check")["errors"], 0)

    def test_patches(self):
        """The usual shapes, their caps, and more points for them."""
        project = self.create()
        wall = "textures/test/wall"

        def call(noun, verb, *arguments):
            return self.result(noun, verb, "a", *arguments, cwd=project)

        def create(shape, *arguments):
            return call("patch", "create", wall, "--shape", shape,
                        "--min", "0 0 0", "--max", "64 32 128", *arguments)

        call("map", "create")
        tube = create("cylinder")
        self.assertEqual((tube["patch"], tube["bounds"]),
                         (0, {"min": [0, 0, 0], "max": [64, 32, 128]}))
        shown = call("patch", "get", "#0", "0")
        self.assertEqual((shown["columns"], shown["rows"]), (9, 3))

        caps = call("patch", "cap", "#0", "0", "--material",
                    "textures/test/floor")["patches"]
        self.assertEqual([one["patch"] for one in caps], [1, 2])
        self.assertEqual([one["bounds"]["max"][2] for one in caps], [0, 128])
        self.assertEqual(call("patch", "get", "#0", "2")["material"],
                         "textures/test/floor")

        # the curve between a wall and a floor
        create("bevel", "--axis", "y", "--turn", "90", "--inside")
        corner = call("patch", "cap", "#0", "3", "--corners")["patches"]
        self.assertEqual(len(corner), 2)

        before = self.map_file(project, "a.map").read_bytes()
        larger, = call("patch", "resize", "#0", "3", "--columns", "7",
                       "--rows", "5")["patches"]
        self.assertEqual((larger["columns"], larger["rows"]), (7, 5))
        self.assertEqual(larger["bounds"]["max"], [64, 32, 128])
        call("patch", "resize", "#0", "3", "--columns", "3", "--rows", "3")
        self.assertEqual(
            call("patch", "get", "#0", "3")["points"][4], [64, 16, 0])
        for _ in range(2):
            call("patch", "flip", "#0", "1", "2")
        self.assertEqual(self.map_file(project, "a.map").read_bytes(), before)

        for code, *arguments in (
            ("invalid-parameter", "create", "a", wall),
            ("invalid-parameter", "create", "a", wall, "--shape", "flat"),
            ("invalid-parameter", "create", "a", wall, "--shape", "bevel",
             "--min", "0 0 0", "--max", "8 8 0"),
            ("invalid-parameter", "create", "a", wall, "--shape", "bevel",
             "--min", "0 0 0", "--max", "8 8 8", "--turn", "45"),
            ("invalid-parameter", "resize", "a", "#0", "0"),
            ("invalid-parameter", "resize", "a", "#0", "0", "--rows", "4"),
        ):
            with self.subTest(arguments):
                error = self.error(CALLED_WRONG, "patch", *arguments,
                                   cwd=project)
                self.assertEqual(error["code"], code)
        create("flat", "--axis", "x")
        self.error(CALLED_WRONG, "patch", "cap", "a", "#0", "6", cwd=project)
        self.assertEqual(call("map", "check")["errors"], 0)

    def test_level(self):
        """A level from nothing, which compiles and plays."""
        project = self.create("--startMap", "level")
        size, wall = 256, 16
        room = [((-size, -size, -wall), (size, size, 0)),
                ((-size, -size, 192), (size, size, 192 + wall))]
        for axis in 0, 1:
            for sign in -1, 1:
                low, high = [-size - wall] * 2, [size + wall] * 2
                low[axis], high[axis] = sorted(
                    (sign * size, sign * (size + wall)))
                room.append(((*low, 0), (*high, 192)))

        def operation(name, **parameters):
            return json.dumps({"operation": name,
                               "parameters": {"map": "level", **parameters}})

        def entity(classname, **keys):
            return operation("entity.create", **{"class": classname},
                             keys=keys)

        box = {"material": "textures/test/wall"}
        lines = [
            operation("map.create"),
            *(operation("brush.create", **box, min=low, max=high)
              for low, high in room),
            operation("patch.create", material="textures/test/curve",
                      columns=3,
                      points=[[(-250, -250, -150)[column],
                               (100, 200, 200)[column], row * 64]
                              for column in range(3) for row in range(3)]),
            entity("light", origin="0 0 128", light_radius="400 400 400"),
            entity("info_player_start", origin="-128 0 8", angle="0"),
            entity("test_mover", name="lift", origin="0 0 32"),
            operation("brush.create", **box, entity="lift", min=[-32, -32, 0],
                      max=[32, 32, 16]),
            entity("test_trigger", name="trigger", target0="lift"),
            operation("brush.create", entity="trigger", min=[-160, -32, 0],
                      material="textures/test/trigger", max=[-96, 32, 64]),
            operation("map.check"),
        ]
        run = self.start("batch", "--atomic", text="\n".join(lines),
                         cwd=project)
        self.assertEqual(run.returncode, DONE, run.stdout)
        check = json.loads(run.stdout.splitlines()[-2])["result"]
        self.assertEqual(check["findings"], [])

        maps = project / "my_project/maps"
        dry = self.result("map", "compile", "level", "--dry-run", cwd=project)
        self.assertEqual([file["path"] for file in dry["files"]],
                         ["maps/level.proc", "maps/level.cm"])
        self.assertFalse((maps / "level.proc").exists())

        # a hole in the walls would be an error
        done = self.result("map", "compile", "level", cwd=project)
        self.assertEqual(done["problems"], [])
        self.assertEqual({(file["path"], file["new"])
                          for file in done["files"]},
                         {("maps/level.proc", True), ("maps/level.cm", True)})
        self.assertTrue((maps / "level.proc").exists())

        # its checksum misses some changes, so an old one is never kept
        collision = (maps / "level.cm").read_text()
        old = re.sub(r"\t\( (-?\d+) ", "\t( 7 ", collision)
        self.assertNotEqual(old, collision)
        (maps / "level.cm").write_text(old)
        self.result("map", "compile", "level", cwd=project)
        self.assertEqual((maps / "level.cm").read_text(), collision)

        # one side of a portal makes it, the others are in its way
        portal = self.result("brush", "create", "level",
                             "textures/editor/visportal", "--min",
                             "-256 -4 0", "--max", "256 4 192", cwd=project)
        problem, *_ = self.result("map", "compile", "level", "--noAAS",
                                  cwd=project)["problems"]
        self.assertIn("multiple area portal sides", problem["message"])
        self.assertEqual((problem["entity"], problem["brush"]),
                         ("#0", portal["brush"]))
        self.result("brush", "delete", "level", "#0", str(portal["brush"]),
                    cwd=project)
        self.result("map", "compile", "level", cwd=project)

        # the world is one of them
        run = self.start("project", "run", "--headless", "--timeout", "50",
                         "--verbose", "--", "+wait", "30", "+quit",
                         cwd=project)
        self.assertEqual(run.returncode, DONE, run.stdout)
        self.assertRegex(run.stderr, r"[.]5 entities spawned")

        # without the wall at -x
        self.result("brush", "delete", "level", "#0", "2",
                    cwd=project)
        leak = self.error(FAILED, "map", "compile", "level", cwd=project)
        self.assertEqual((leak["code"], leak["file"]),
                         ("map-leaks", "maps/level.map"))
        self.assertGreater(leak["line"], 0)
        self.assertIn(leak["details"]["leaksTo"],
                      ("light_1", "info_player_start_1", "lift", "trigger"))
        self.assertGreater(len(leak["details"]["leak"]), 1)
        self.assertFalse((maps / "level.lin").exists())
        self.result("map", "compile", "level", "--noFlood", cwd=project)

    def test_compiler_error(self):
        """The compiler says where the light is, sk4 which one."""
        project = self.create()
        self.result("map", "create", "dark", cwd=project)
        self.result("entity", "create", "dark", "light", "origin=1 2 3",
                    cwd=project)
        self.result("entity", "unset", "dark", "light_1", "name", cwd=project)

        error = self.error(FAILED, "map", "compile", "dark", cwd=project)
        self.assertEqual((error["code"], error["file"]),
                         ("game-failed", "maps/dark.map"))
        self.assertEqual(error["details"]["entity"], "#1")
        self.assertGreater(error["line"], 0)


class DemoMapTest(DemoTest):
    def test_compile(self):
        """A map in a pk4 is compiled into the project."""
        project = self.create()
        done = self.result("map", "compile", "game/demo_mars_city1",
                           "--noAAS", cwd=project)
        self.assertEqual([file["path"] for file in done["files"]],
                         ["maps/game/demo_mars_city1.cm",
                          "maps/game/demo_mars_city1.proc"])
        self.assertTrue(
            (project / "my_project" / done["files"][0]["path"]).exists())

        # one brush of it has a side twice
        problem, = done["problems"]
        self.assertEqual((problem["entity"], problem["brush"]), ("#0", 798))


if __name__ == "__main__":
    unittest.main()
