#!/usr/bin/env python3
"""Decls: what sk4 finds, shows and checks.

    decl_test.py <sk4> [unittest arguments]
"""

import json
import unittest

from harness import CALLED_WRONG, DONE, FAILED, DemoTest, Sk4Test


class DeclTest(Sk4Test):
    def names(self, *arguments, **options):
        return [decl["name"] for decl in
                self.result("decl", "list", *arguments, **options)["decls"]]

    def write(self, project, path, text):
        self.result("file", "write", path, text, cwd=project)

    # ------------------------------------------------------------ reading

    def test_types(self):
        types = {entry["type"]: entry for entry in
                 self.result("decl", "types", data=False)["types"]}
        self.assertEqual(types["material"]["folder"], "materials")
        self.assertEqual(types["entityDef"]["extension"], ".def")
        self.assertNotIn("folder", types["table"])

    def test_list(self):
        self.assertEqual(self.names("TEST_*", "--type", "table"),
                         ["test_ramp", "test_steps", "test_clamped"])
        self.assertEqual(self.names("test_r*"), ["test_ramp", "test_ragdoll"])
        self.assertEqual(self.names("test_ram"), [])

        beep, = self.result("decl", "list", "--type", "sound")["decls"]
        self.assertEqual(beep, {"type": "sound", "name": "test_beep",
                                "file": "sound/test.sndshd", "line": 1})

    def test_list_of_project(self):
        project = self.create()
        self.assertEqual(self.names("--from", "project", cwd=project), [])

        # a file of the project hides one of the game with its path
        self.write(project, "sound/test.sndshd", "sound mine {\n}\n")
        self.write(project, "skins/new.skin", "skin new {\n}\n")
        self.assertEqual(self.names("--from", "project", cwd=project),
                         ["new", "mine"])
        self.assertNotIn("test_beep", self.names(cwd=project))
        self.assertIn("test_box", self.names("--from", "game", cwd=project))

    def test_show(self):
        table = self.result("decl", "show", "table", "Test_Ramp")
        self.assertEqual(table["text"], "table test_ramp { { 0, 1 } }")
        self.assertEqual((table["file"], table["line"]),
                         ("materials/decls.mtr", 3))
        self.assertEqual(table["source"], {
            "type": "loose",
            "path": str(self.data / "base/materials/decls.mtr")})
        self.assertNotIn("keys", table)

        self.assertEqual(
            self.error(FAILED, "decl", "show", "skin", "nix")["code"],
            "not-found")
        self.error(CALLED_WRONG, "decl", "show", "nix", "nix")

    def test_inheritance(self):
        derived = self.result("decl", "show", "entityDef", "test_derived")
        self.assertEqual(derived["ancestors"],
                         ["test_middle", "test_base", "test_box"])
        self.assertNotIn("missing", derived)

        keys = {key["key"]: (key["value"], key["from"])
                for key in derived["keys"]}
        self.assertEqual(keys, {
            "health": ("20", "test_derived"),
            "name": ("derived", "test_derived"),
            "color": ("0 1 0", "test_middle"),
            "spawnclass": ("idStaticEntity", "test_base"),
            "size": ("8 8 8", "test_base"),
            "editor_usage": ("not for the game", "test_base"),
            "density": ("0.1", "test_box"),
            "friction": ("0.2", "test_box"),
            "bouncyness": ("0.4", "test_box"),
            "mass": ("40", "test_box"),
        })

        orphan = self.result("decl", "show", "entityDef", "test_orphan")
        self.assertEqual(orphan["missing"], ["there_is_no_such_def"])

    def test_class(self):
        project = self.create()
        self.write(project, "def/mine.def", """\
entityDef mine_base {
    "spawnclass"            "idLight"
    "editor_color"          "0 1 0"
    "editor_usage2"         "in three."
    "editor_usage"          "A text"
    "editor_usage1"         "in parts,"
    "editor_float delay"    "seconds"
    "editor_snd snd_on"     "when it goes on"
    "delay"                 "1"
}
entityDef mine {
    "inherit"               "mine_base"
    "delay"                 "2"
}
""")
        mine = self.result("class", "show", "mine", cwd=project)
        self.assertEqual(mine["usage"], "A text in parts, in three.")
        self.assertEqual(mine["editor"], {"color": "0 1 0"})
        self.assertEqual(mine["ancestors"], ["mine_base"])
        self.assertEqual(mine["keys"], [
            {"key": "delay", "type": "number", "help": "seconds",
             "value": "2", "from": "mine"},
            {"key": "spawnclass", "value": "idLight", "from": "mine_base"},
            {"key": "snd_on", "type": "sound", "help": "when it goes on",
             "from": "mine_base"},
        ])
        self.error(FAILED, "class", "show", "nix")

    # ------------------------------------------------------------ checking

    def test_check(self):
        def check(kind, name):
            return self.result("decl", "check", "--type", kind, "--name", name)

        for kind, name in (("material", "test/everything"),
                           ("sound", "test_beep"), ("skin", "test/box"),
                           ("entityDef", "test_derived"),
                           ("particle", "test_smoke"), ("fx", "test_fx"),
                           ("articulatedFigure", "cart")):
            self.assertEqual(check(kind, name), {
                "valid": True, "problems": [], "damaged": [], "notParsed": []})

        broken = check("material", "test/syntax_error")
        self.assertFalse(broken["valid"])
        self.assertEqual(broken["damaged"], ["test/syntax_error"])
        problem, = broken["problems"]
        self.assertIn("thisIsNoKeyword".lower(), problem["message"].lower())
        self.assertEqual(problem["file"], "materials/decls.mtr")

        orphan, = check("entityDef", "test_orphan")["problems"]
        self.assertEqual((orphan["file"], orphan["line"]),
                         ("def/decls.def", 27))

        model = check("model", "figure")
        self.assertEqual((model["valid"], model["notParsed"]),
                         (True, ["figure"]))

    def test_check_project(self):
        project = self.create()
        self.assertTrue(self.result("decl", "check", cwd=project)["valid"])

        self.write(project, "materials/mine.mtr", """\
test/clip { }
mine/table
{
    {
        map     _white
        alpha   mine_table[ time ]
    }
}

table mine_table { { 1, 2 } }
mine/broken
{
    nothing
}
""")
        result = self.result("decl", "check", cwd=project)
        self.assertEqual([(problem["file"], problem["line"])
                          for problem in result["problems"]],
                         [("materials/mine.mtr", 1),
                          ("materials/mine.mtr", 11)])
        self.assertIn("materials/decls.mtr", result["problems"][0]["message"])
        self.assertEqual(result["damaged"], ["mine/broken"])

        self.assertEqual(
            self.error(FAILED, "decl", "check", "--file", "default.cfg")
            ["code"], "not-found")
        self.error(CALLED_WRONG, "decl", "check", "--name", "mine/broken")

    def test_check_unsaved(self):
        """The engine started before the change and gets the new text."""
        project = self.create()
        self.write(project, "materials/mine.mtr",
                   "mine/a {\n\tnothing\n}\n")
        check = {"operation": "decl.check",
                 "parameters": {"file": "materials/mine.mtr"}}

        def write(path, text):
            return {"operation": "file.write",
                    "parameters": {"path": path, "text": text}}

        lines = [check,
                 write("materials/mine.mtr",
                       "\n\n\nmine/a {\n\t{ map _white\nred mine_t[ 0 ] }\n}\n"
                       "mine/b {\n\tnothing\n}\n"),
                 write("materials/tables.mtr", "table mine_t { { 0, 1 } }\n"),
                 check]
        for options in (["--dry-run"], [], ["--atomic"]):
            run = self.start("batch", *options, cwd=project,
                             text="\n".join(map(json.dumps, lines)))
            self.assertEqual(run.returncode, DONE, run.stdout)
            answers = [json.loads(line)["result"]
                       for line in run.stdout.splitlines()]

            if "--dry-run" in options:
                self.assertEqual(answers[0]["damaged"], ["mine/a"])
            self.assertEqual(answers[3]["damaged"], ["mine/b"])
            self.assertEqual([problem["line"]
                              for problem in answers[3]["problems"]], [8])


    def test_check_moved(self):
        """A place in a decl is right after the decl has moved."""
        project = self.create()
        text = "entityDef mine {\n\t\"a\" \"1\"\n\t\"a\" \"2\"\n}\n"
        self.write(project, "def/mine.def", "\n\n\n" + text)

        lines = [{"operation": "decl.check", "parameters": {}},
                 {"operation": "file.write",
                  "parameters": {"path": "def/mine.def", "text": text}},
                 {"operation": "decl.check", "parameters": {}}]
        run = self.start("batch", cwd=project,
                         text="\n".join(map(json.dumps, lines)))
        answers = [json.loads(line)["result"]
                   for line in run.stdout.splitlines()]
        self.assertEqual([answers[at]["problems"][0]["line"] for at in (0, 2)],
                         [6, 3])


class DemoDeclTest(DemoTest):
    def test_all(self):
        """The numbers are those that the engine lists."""
        decls = self.result("decl", "list")["decls"]
        self.assertGreater(len(decls), 10000)
        self.assertEqual(len({(decl["type"], decl["name"])
                              for decl in decls}), len(decls))

    def test_imp(self):
        imp = self.result("decl", "show", "entityDef", "monster_demon_imp")
        self.assertEqual(imp["source"]["type"], "pk4")
        self.assertIn("monster_default", imp["ancestors"])

        light = self.result("class", "show", "light")
        types = {key["key"]: key.get("type") for key in light["keys"]}
        self.assertEqual(types["texture"], "material")

        self.assertTrue(self.result("decl", "check", "--file",
                                    "def/monster_demon_imp.def")["valid"])


if __name__ == "__main__":
    unittest.main()
