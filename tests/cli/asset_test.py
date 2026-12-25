#!/usr/bin/env python3
"""Assets: what sk4 says about them.

    asset_test.py <sk4> [unittest arguments]
"""

import unittest

from harness import CALLED_WRONG, FAILED, DemoTest, Sk4Test


class AssetTest(Sk4Test):
    def references(self, kind, name, **options):
        return self.result("asset", "references", kind, name, **options)

    def test_references(self):
        found = self.references("material", "textures/test/wall")
        users = {(user["file"], user.get("in"), user.get("key"))
                 for user in found["usedBy"]}

        self.assertIn(("skins/test.skin", "skin test/box", "to"), users)
        self.assertIn(("particles/test.prt", "particle test_smoke",
                       "material"), users)
        self.assertIn(("maps/rooms.map", "entity #0", "material"), users)
        self.assertEqual({entry["type"] for entry in found["uses"]}, {"image"})
        self.assertGreater(len(found["limits"]), 1)

        smoke = self.references("particle", "test_smoke")["usedBy"]
        self.assertIn("fx/test.fx", [user["file"] for user in smoke])

    def test_uses(self):
        project = self.create()
        self.result("decl", "create", "entityDef", "mine", '''{
            "inherit"       "test_box"
            "model"         "models/nix.lwo"
            "snd_open"      "test_beep"
            "mtr_glow"      "no/such/material"
        }''', cwd=project)
        uses = self.references("entityDef", "mine", cwd=project)["uses"]
        self.assertEqual(
            {(use["type"], use["name"], use["exists"]) for use in uses},
            {("entityDef", "test_box", True),
             ("file", "models/nix.lwo", False),
             # nobody wrote such a decl, so the engine looks for an image
             ("image", "no/such/material", False),
             ("sound", "test_beep", True)})

    def test_scripts(self):
        """Nobody knows what a string of a script is."""
        project = self.create()
        self.result("file", "write", "script/mine.script",
                    'void f() { sys.spawn( "test_box" ); }\n', cwd=project)
        maybe = self.references("entityDef", "test_box", cwd=project)["maybe"]
        self.assertIn({"file": "script/mine.script", "line": 1}, maybe)

    def test_image(self):
        image = self.result("image", "info", "guis/assets/bustout/level1.tga")
        self.assertEqual(image["name"], "guis/assets/bustout/level1")
        self.assertEqual(
            [(file["path"], file["format"], file["origin"]["type"])
             for file in image["files"]],
            [("guis/assets/bustout/level1.tga", "TGA", "loose")])
        self.assertNotIn("problem", image["files"][0])

    def test_sound(self):
        shader = self.result("sound", "info", "test_beep")
        self.assertEqual([file["path"] for file in shader["files"]],
                         ["sound/test/beep.wav"])

        # an .ogg takes the place of a .wav
        tone = self.result("sound", "info", "sound/test/tone.wav")["files"][0]
        self.assertEqual((tone["path"], tone["format"]),
                         ("sound/test/tone.ogg", "OGG"))
        self.assertGreater(tone["seconds"], 0)

    def test_model(self):
        figure = self.result("model", "info", "models/figure/figure.md5mesh")
        self.assertIsNone(figure["joints"][0]["parent"])
        self.assertEqual(figure["joints"][1]["parent"],
                         figure["joints"][0]["name"])
        self.assertGreater(figure["surfaces"][0]["triangles"], 0)

        box = self.result("model", "info", "models/normals.ase")
        self.assertNotIn("joints", box)
        self.assertGreater(box["surfaces"][0]["vertices"], 0)
        self.assertLess(box["bounds"]["min"][0], box["bounds"]["max"][0])

    def test_broken_model(self):
        project = self.create()
        self.result("file", "write", "models/bad.lwo", "nix", cwd=project)
        self.assertEqual(
            self.error(FAILED, "model", "info", "models/bad.lwo",
                       cwd=project)["code"], "invalid-file")

    def test_place(self):
        """Each kind gets the entity that shows it."""
        project = self.create()
        for name in "static", "animate", "emitter":
            self.result("decl", "create", "entityDef", f"func_{name}",
                        '{ "spawnclass" "idStaticEntity" }', cwd=project)

        def place(*arguments, **options):
            return self.result("asset", "place", "rooms", *arguments,
                               "--origin", "8 0 16", cwd=project, **options)

        ball = place("model", "models/normals.ase")
        self.assertEqual(ball["class"], "func_static")
        self.assertEqual(ball["keys"], {
            "classname": "func_static", "name": ball["entity"],
            "model": "models/normals.ase", "origin": "8 0 16"})
        self.assertEqual(
            self.result("entity", "get", "rooms", ball["entity"],
                        cwd=project)["keys"], ball["keys"])

        figure = place("model", "figure")
        self.assertEqual((figure["class"], figure["keys"]["anim"]),
                         ("func_animate", "idle"))
        smoke = place("particle", "test_smoke")
        self.assertEqual((smoke["class"], smoke["keys"]["model"]),
                         ("func_emitter", "test_smoke.prt"))
        self.assertEqual(place("entityDef", "test_box")["class"], "test_box")

    def test_place_errors(self):
        project = self.create()
        self.result("decl", "create", "entityDef", "gate",
                    '{ "editor_mins" "?" }', cwd=project)

        def fail(kind, name):
            return self.error(FAILED, "asset", "place", "rooms", kind, name,
                              "--origin", "0 0 0", cwd=project)

        self.assertEqual(fail("entityDef", "nix")["code"], "not-found")
        self.assertEqual(fail("entityDef", "gate")["code"], "not-supported")
        self.assertIn("asset references", fail(
            "model", "models/figure/figure.md5mesh")["hint"])
        self.assertIn("func_emitter",
                      fail("particle", "test_smoke")["message"])

    def test_errors(self):
        for kind in "image", "sound", "model":
            self.assertEqual(self.error(FAILED, kind, "info", "nix")["code"],
                             "not-found")
        for kind in "material", "image", "file":
            self.assertEqual(
                self.error(FAILED, "asset", "references", kind, "nix")["code"],
                "not-found")
        self.error(CALLED_WRONG, "asset", "references", "nix", "nix")


class DemoAssetTest(DemoTest):
    def test_references(self):
        imp = self.result("asset", "references", "file",
                          "models/md5/monsters/imp/imp.md5mesh")
        self.assertIn("model monster_demon_imp",
                      [user["in"] for user in imp["usedBy"]])
        self.assertEqual(imp["uses"], [
            {"type": "material", "name": "models/monsters/imp/imp",
             "exists": True, "count": 1}])

    def test_model_decl(self):
        """By the name of the decl that has the mesh, or inherits it."""
        imp = self.result("model", "info", "monster_demon_imp")
        self.assertEqual(imp["path"], "models/md5/monsters/imp/imp.md5mesh")
        self.assertEqual([surface["material"] for surface in imp["surfaces"]],
                         ["models/monsters/imp/imp"])
        self.assertIn({"name": "Body", "parent": "origin"}, imp["joints"])


if __name__ == "__main__":
    unittest.main()
