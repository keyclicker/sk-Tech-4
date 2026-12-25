#!/usr/bin/env python3
"""Decls: what sk4 finds, shows and checks.

    decl_test.py <sk4> [unittest arguments]
"""

import json
import unittest

from harness import CALLED_WRONG, DATA, DONE, FAILED, DemoTest, Sk4Test


class DeclTest(Sk4Test):
    def names(self, *arguments, **options):
        return [decl["name"] for decl in
                self.result("decl", "list", "--limit", "0", *arguments,
                            **options)["decls"]]

    def write(self, project, path, text):
        self.result("file", "write", path, text, cwd=project)

    # ------------------------------------------------------------ reading

    def test_types(self):
        types = {entry["type"]: entry for entry in
                 self.result("decl", "types", data=False)["types"]}
        self.assertEqual(types["material"]["folder"], "materials")
        self.assertEqual(types["entityDef"]["extension"], ".def")
        self.assertEqual(types["table"]["folder"], "materials")

    def test_list(self):
        self.assertEqual(self.names("TEST_*", "--type", "table"),
                         ["test_ramp", "test_steps", "test_clamped"])
        self.assertEqual(self.names("test_r*"), ["test_ramp", "test_ragdoll"])
        self.assertEqual(self.names("test_ram"), [])

        beep, = self.result("decl", "list", "--type", "sound")["decls"]
        self.assertEqual(beep, {"type": "sound", "name": "test_beep",
                                "file": "sound/test.sndshd", "line": 1})

        everything = self.result("decl", "list", "--limit", "0")
        self.assertEqual(everything["total"], len(everything["decls"]))
        self.assertEqual(self.result("decl", "list", "--limit", "2"),
                         {"total": everything["total"],
                          "decls": everything["decls"][:2]})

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
    "spawnclass"            "idMover"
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
            {"key": "spawnclass", "value": "idMover", "from": "mine_base"},
            {"key": "snd_on", "type": "sound", "help": "when it goes on",
             "from": "mine_base"},
        ])
        self.error(FAILED, "class", "show", "nix")

        # keys that only the engine knows
        light = {key["key"]: key for key in
                 self.result("class", "show", "light")["keys"]}
        self.assertEqual((light["light_radius"]["type"],
                          light["light_radius"]["from"]), ("vector", "engine"))
        self.assertEqual(light["spawnclass"]["from"], "light")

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
                "valid": True, "problems": [], "damaged": [], "notParsed": [],
                "missing": []})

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

    def test_check_missing(self):
        """What a decl uses and nobody has made is told, but no mistake."""
        project = self.create()
        self.write(project, "materials/mine.mtr", """\
mine/wall
{
    qer_editorimage textures/mine/editor.tga
    diffusemap      textures/mine/wall.tga
}
""")
        self.write(project, "def/mine.def", """\
entityDef mine
{
    "model"     "models/mine/box.ase"
    "mtr_wall"  "mine/wall"
}
""")
        result = self.result("decl", "check", cwd=project)
        self.assertTrue(result["valid"])
        self.assertCountEqual(result["missing"], [
            {"type": "image", "name": "textures/mine/wall",
             "usedBy": "mine/wall"},
            {"type": "file", "name": "models/mine/box.ase", "usedBy": "mine"},
        ])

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


    # ------------------------------------------------------------ changes

    def test_create(self):
        project = self.create()
        file = project / "my_project/materials/my_project.mtr"
        create = ["decl", "create", "material", "mine/Wall"]

        dry = self.result(*create, "{ }", "--dry-run", cwd=project)
        self.assertEqual(dry["files"][0]["path"], "materials/my_project.mtr")
        self.assertFalse(file.exists())

        made = self.result(*create, "{\n\ttwosided\n}", cwd=project)
        self.assertEqual((made["name"], made["file"], made["line"]),
                         ("mine/wall", "materials/my_project.mtr", 1))
        self.result("decl", "create", "table", "mine_t", "{ { 0, 1 } }",
                    cwd=project)
        self.assertEqual(file.read_text(), "mine/Wall\n{\n\ttwosided\n}\n\n"
                                           "table mine_t { { 0, 1 } }\n")

        self.result("decl", "create", "entityDef", "mine", "{ }", "--file",
                    "def/other.def", cwd=project)
        self.assertTrue((project / "my_project/def/other.def").exists())

        for code, *arguments in (
                ("already-exists", "material", "MINE/wall", "{ }"),
                ("already-exists", "material", "test/clip", "{ }"),
                ("invalid-parameter", "material", "a b", "{ }"),
                ("invalid-parameter", "material", "a", "{ } b { }"),
                ("invalid-parameter", "material", "a", "{ }", "--file",
                 "a.mtr")):
            error = self.error(
                CALLED_WRONG if code == "invalid-parameter" else FAILED,
                "decl", "create", *arguments, cwd=project)
            self.assertEqual(error["code"], code)
        self.assertEqual(
            self.error(FAILED, "decl", "create", "skin", "a", "{ }")["code"],
            "no-project")

    def test_set(self):
        """A file of the game gets a copy in the project, and stays."""
        project = self.create()
        before = (DATA / "base/def/test.def").read_text()
        file = project / "my_project/def/test.def"
        box = ["decl", "set", "entityDef", "test_box"]
        unset = ["decl", "unset", *box[2:]]

        self.result(*box, "mass=50", cwd=project)
        self.assertEqual(file.read_text(),
                         before.replace('"mass"\t\t\t\t"40"',
                                        '"mass"\t\t\t\t"50"', 1))
        self.assertEqual((self.data / "base/def/test.def").read_text(), before)

        self.result(*box, "new=x", "size=8 8 8", cwd=project)
        self.assertIn('"mass"\t\t\t\t"50"\n\t"new"\t\t\t\t"x"\n\t"size"\t\t\t\t"8 8 8"\n}',
                      file.read_text())
        self.result(*unset, "NEW", "size", cwd=project)
        self.result(*box, "mass=40", cwd=project)
        self.assertEqual(file.read_text(), before)

        # what `show` says can be given back
        text = self.result("decl", "show", "sound", "test_beep")["text"]
        self.result("decl", "set", "sound", "test_beep", "--text",
                    text.replace("-6", "-3"), cwd=project)
        self.assertIn("-3", self.result("decl", "show", "sound", "test_beep",
                                        cwd=project)["text"])

        for arguments in (["a"], ["--text", "{ }", "a=b"], [],
                          ["--text", "{"]):
            self.error(CALLED_WRONG, *box, *arguments, cwd=project)
        self.error(CALLED_WRONG, "decl", "set", "skin", "test/box", "a=b",
                   cwd=project)
        self.error(FAILED, *unset, "nix", cwd=project)

    def test_rename(self):
        project = self.create()
        content = project / "my_project"

        def rename(kind, name, new, *options):
            return self.result("decl", "rename", kind, name, new, *options,
                               cwd=project)

        # in decls, in maps and in itself
        dry = rename("entityDef", "test_box", "crate", "--dry-run")
        files = {file["path"] for file in dry["files"]}
        self.assertLessEqual({"def/test.def", "def/decls.def",
                              "maps/rooms.map"}, files)
        self.assertEqual(dry["usedBy"], [])
        self.assertFalse((content / "def").exists())

        renamed = rename("entityDef", "test_box", "crate")
        self.assertEqual(renamed["name"], "crate")
        self.assertGreater(renamed["references"], 1)
        self.assertEqual(self.result("asset", "references", "entityDef",
                                     "crate", cwd=project)["maybe"], [])
        self.error(FAILED, "decl", "show", "entityDef", "test_box",
                   cwd=project)

        # and back, to the byte
        rename("entityDef", "crate", "test_box")
        for path in files:
            self.assertEqual((content / path).read_bytes(),
                             (DATA / "base" / path).read_bytes())

        # an extension is no part of the name
        rename("particle", "test_smoke", "test_steam")
        self.assertIn('"test_steam.prt"',
                      (content / "fx/test.fx").read_text())

        answer = self.answer("decl", "rename", "material",
                             "textures/test/wall", "textures/test/new",
                             cwd=project)
        self.assertIn("compiled again", answer["warnings"][0]["message"])

        self.assertEqual(
            self.error(FAILED, "decl", "rename", "table", "test_ramp",
                       "test_steps", cwd=project)["code"], "already-exists")

    def test_delete(self):
        project = self.create()
        self.write(project, "def/zz.def", "entityDef test_middle { }\n")

        answer = self.answer("decl", "delete", "entityDef", "test_middle",
                             cwd=project)
        user, = answer["result"]["usedBy"]
        self.assertEqual((user["in"], user["key"]),
                         ("entityDef test_derived", "inherit"))
        self.assertEqual(answer["warnings"][0]["file"], "def/zz.def")

        text = (project / "my_project/def/decls.def").read_text()
        self.assertNotIn("test_middle {", text)
        self.assertIn('}\n\n// its own values win', text)


class DemoDeclTest(DemoTest):
    def test_all(self):
        """The numbers are those that the engine lists."""
        decls = self.result("decl", "list", "--limit", "0")["decls"]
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

    def test_rename(self):
        """In a map of 10 MB, and nothing gets lost on the way."""
        project = self.create()
        wall = "textures/base_wall/lfwall13f3"
        path = "maps/game/demo_mars_city1.map"

        self.result("decl", "rename", "material", wall, "textures/my/wall",
                    cwd=project)
        renamed = (project / "my_project" / path).read_text("latin-1")
        original = self.result("file", "read", path)["text"]
        self.assertEqual(renamed.replace("textures/my/wall", wall)
                         .replace("\r\n", "\n"),
                         original.replace("\r\n", "\n"))
        self.assertGreater(renamed.count("textures/my/wall"), 50)


if __name__ == "__main__":
    unittest.main()
