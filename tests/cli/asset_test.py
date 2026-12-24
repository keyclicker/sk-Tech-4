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

    def test_errors(self):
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


if __name__ == "__main__":
    unittest.main()
