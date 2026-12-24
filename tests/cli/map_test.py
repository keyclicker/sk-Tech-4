#!/usr/bin/env python3
"""Look at maps and change them with sk4.

    map_test.py <sk4> [unittest arguments]
"""

import json
import unittest

from harness import CALLED_WRONG, FAILED, Sk4Test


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

        # an address is a number if the name is there twice
        twice = "".join('{\n"classname" "light"\n"name" "twin"\n}\n'
                        for _ in range(2))
        self.map_file(project, "a.map").write_bytes(before + twice.encode())
        error = self.error(FAILED, "entity", "get", "a", "twin", cwd=project)
        self.assertEqual(error["code"], "ambiguous")
        found = self.result("entity", "find", "a", "--name", "twin",
                            cwd=project)["entities"]
        self.assertEqual([one["entity"] for one in found], ["#1", "#2"])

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


if __name__ == "__main__":
    unittest.main()
