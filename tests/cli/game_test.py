#!/usr/bin/env python3
"""Play a level that sk4 has built: a player, a trigger, a door and a light.

    game_test.py <sk4> [unittest arguments]
"""

import json
import unittest

from harness import DONE, FAILED, DemoTest, Sk4Test

# two engines at once on a busy machine, with a sanitizer
TIMEOUT = 100

# no GPU, or a build without the client
NO_GRAPHICS = "no-gpu", "file-error"


def line(operation, **parameters):
    return json.dumps({"operation": operation, "parameters": parameters})


def level():
    """The lines of a batch that build it.

    A room along x: the player stands at -200 and looks at the door at 100.
    The trigger between them opens the door and turns on the light.
    """
    def brush(low, high, entity="#0", material="textures/test/wall"):
        return line("brush.create", map="level", entity=entity, min=low,
                    max=high, material=material)

    def entity(classname, **keys):
        return line("entity.create", map="level", keys=keys,
                    **{"class": classname})

    return [
        line("map.create", map="level"),
        brush([-272, -144, -16], [272, 144, 0]),
        brush([-272, -144, 128], [272, 144, 144]),
        brush([-272, -144, 0], [-256, 144, 128]),
        brush([256, -144, 0], [272, 144, 128]),
        brush([-256, -144, 0], [256, -128, 128]),
        brush([-256, 128, 0], [256, 144, 128]),
        entity("info_player_start", origin="-200 0 8", angle="0"),
        entity("light", name="lamp", origin="0 0 100",
               light_radius="300 300 300", start_off="1"),
        entity("class_door", name="door", origin="104 0 0", movedir="90",
               lip="0", wait="-1"),
        brush([100, -48, 0], [108, 48, 100], entity="door"),
        entity("test_trigger", name="trigger", target0="door",
               target1="lamp", wait="-1"),
        brush([-60, -64, 0], [-20, 64, 100], entity="trigger",
              material="textures/test/trigger"),
        line("map.check", map="level"),
        line("map.compile", map="level"),
    ]


WALK = [
    line("game.check", entity="door", property="door.state", equals="closed"),
    line("game.check", entity="lamp", property="light.on", equals=False),
    line("game.input", forward=1),
    line("game.wait", entity="door", property="door.state", equals="opening",
         tics=300),
    line("game.check", entity="lamp", property="light.on", equals=True),
    line("game.input"),
    line("game.wait", entity="door", property="door.state", equals="open",
         tics=600),
]


class GameTest(Sk4Test):
    def setUp(self):
        super().setUp()
        self.project = self.create("--startMap", "level")
        self.play(*level())

    def play(self, *lines, code=DONE, **options):
        """The answers to a batch, None as code is for any."""
        run = self.start("batch", text="\n".join(lines), cwd=self.project,
                         **options)
        if code is not None:
            self.assertEqual(run.returncode, code, run.stdout + run.stderr)
        answers = [json.loads(text) for text in run.stdout.splitlines()]
        self.assertEqual(len(answers), len(lines))
        return answers

    def write_tests(self, name, *lines):
        folder = self.project / "tests"
        folder.mkdir(exist_ok=True)
        (folder / name).write_text("\n".join(lines) + "\n")

    def start_game(self, **parameters):
        return line("game.start", timeout=TIMEOUT, **parameters)

    # ------------------------------------------------------------ a game

    def test_walk(self):
        """The same lines are the same game, three times."""
        lines = [
            self.start_game(),
            *WALK,
            line("game.get", entity="player", physics=True),
            line("game.get", entity="door"),
            line("game.find"),
            line("game.stop"),
        ]
        runs = [self.play(*lines) for _ in range(3)]
        self.assertEqual(runs[0], runs[1])
        self.assertEqual(runs[0], runs[2])

        start, *_, player, door, found, _ = [a["result"] for a in runs[0]]
        self.assertEqual((start["map"], start["tic"], start["playing"]),
                         ("level", 25, True))
        self.assertGreater(player["origin"][0], -76)
        self.assertEqual(player["name"], "player1")
        self.assertIn("AI_ONGROUND", player["script"])
        self.assertEqual(player["player"]["weapon"], "weapon_thrower")
        self.assertEqual(len(player["physics"]["bodies"]), 1)

        self.assertEqual((door["class"], door["type"]),
                         ("class_door", "idDoor"))
        self.assertEqual(door["spawnArgs"]["movedir"], "90")
        names = [entity["name"] for entity in found["entities"]]
        self.assertEqual(found["total"], len(names))
        self.assertLessEqual({"door", "lamp", "player1"},
                             set(names))

    def test_input(self):
        def view(answer):
            return answer["result"]["player"]["view"]

        _, _, turned, _, aimed, _, jumped, left = self.play(
            self.start_game(),
            line("game.input", yaw=90, pitch=20),
            line("game.step"),
            line("game.input", at="lamp"),
            line("game.step"),
            line("game.input", up=1),
            line("game.step", tics=8),
            line("game.input", right=-1, yaw=0),
        )
        self.assertAlmostEqual(view(turned)[1], 90, delta=0.1)
        self.assertAlmostEqual(view(turned)[0], 20, delta=0.1)
        self.assertAlmostEqual(view(aimed)[1], 0, delta=0.5)
        self.assertLess(view(aimed)[0], 0)
        self.assertGreater(jumped["result"]["player"]["origin"][2],
                           aimed["result"]["player"]["origin"][2] + 5)
        self.assertTrue(left["ok"])

    def test_look(self):
        """At a screen, which is not the middle of its entity, or a place."""
        def stand(**parameters):
            return line("brush.create", map="level", entity="stand",
                        **parameters)

        # the player is at -200 and looks along x
        self.play(
            line("file.write", path="materials/screen.mtr",
                 text="mine/screen { guiSurf entity }"),
            line("entity.create", map="level", keys={
                "name": "stand", "origin": "-140 0 0",
                "gui": "guis/test.gui"}, **{"class": "test_scripted"}),
            stand(material="textures/test/wall", min=[-140, -8, 0],
                  max=[-120, 8, 60]),
            stand(material="mine/screen", min=[-140, -8, 80],
                  max=[-136, 8, 96]),
            line("map.compile", map="level"))
        stand, _, seen, _, walked, _ = self.play(
            self.start_game(),
            line("game.get", entity="stand"),
            line("game.input", at="stand"),
            line("game.step"),
            line("game.input", toward=[-200, 100, 0], forward=1),
            line("game.step", tics=30),
            line("game.input", at="stand", toward=[0, 0, 0]),
            code=FAILED)[1:]
        self.assertEqual(len(stand["result"]["screens"]), 6)
        pitch, yaw, _ = seen["result"]["player"]["view"]
        self.assertLess(pitch, -5)
        self.assertAlmostEqual(yaw, 0, delta=0.5)

        x, y, _ = walked["result"]["player"]["origin"]
        self.assertAlmostEqual(x, -200, delta=4)
        self.assertGreater(y, 20)

    def test_death(self):
        """The game goes back to the menu, and an error says why."""
        *_, answer = self.play(
            self.start_game(),
            line("game.command", command="kill"),
            line("game.step", tics=300),
            line("game.input", attack=True),
            line("game.step", tics=300),
            line("game.get", entity="door"),
            code=FAILED)
        self.assertIn("death", answer["error"]["hint"])

    def test_change(self):
        """Without the player: triggers, events and commands."""
        answers = self.play(
            self.start_game(cvars={"g_gravity": "500"}),
            line("game.trigger", entity="trigger"),
            line("game.step"),
            line("game.check", entity="door", property="door.state",
                 equals="opening"),
            line("game.call", entity="lamp", event="Off"),
            line("game.check", entity="lamp", property="light.on",
                 equals=False),
            line("game.call", entity="player", event="getOrigin"),
            line("game.command", command="g_gravity"),
            line("game.command", command="setviewpos 0 100 76 45"),
            line("game.step"),
            line("game.check", entity="player", near=[0, 100, 8]),
            line("game.call", entity="door", event="remove"),
            line("game.wait", entity="door", exists=False, tics=5),
            line("game.command", command="spawn light name crate"),
            line("game.find", name="cra*"),
        )
        self.assertEqual(answers[6]["result"]["returned"][0], -200)
        self.assertIn('"500"', answers[7]["result"]["output"])
        self.assertEqual(answers[-1]["result"]["total"], 1)

    def test_wrong(self):
        """Mistakes say how it is done right."""
        def error(answer):
            return answer["error"]

        answers = self.play(
            line("game.state"),
            self.start_game(),
            self.start_game(),
            line("game.get", entity="dor"),
            line("game.check", entity="door", property="door.stat",
                 equals="open"),
            line("game.check", entity="door"),
            line("game.check", entity="door", property="door.state", min=1),
            line("game.check", entity="door", property="door.state",
                 equals="open"),
            line("game.wait", entity="door", property="door.state",
                 equals="open", tics=20),
            line("game.call", entity="door", event="opn"),
            line("game.call", entity="door", event="setKey"),
            line("game.input", forward=2),
            line("game.step", tics=0),
            line("game.picture"),
            line("game.stop"),
            line("game.stop"),
            code=FAILED)
        codes = [answer.get("error", {}).get("code") for answer in answers]
        self.assertEqual(codes, [
            "no-game", None, "already-exists", "not-found", "not-found",
            "invalid-parameter", "invalid-parameter", "check-failed",
            "check-failed", "not-found", "invalid-parameter",
            "invalid-parameter", "invalid-parameter", "not-supported", None,
            "no-game"])
        self.assertIn("state, blocked", error(answers[4])["hint"])
        self.assertEqual(error(answers[7])["details"]["value"], "closed")
        self.assertEqual(
            error(answers[8])["message"],
            'after 20 tics "door.state" of "door" is "closed", not "open"')
        self.assertIn("open", error(answers[9])["details"]["events"])

    def test_no_map(self):
        for name, message in (("nix", "Can't find map maps/nix.map"),
                              ("rooms", "couldn't load maps/rooms")):
            answer, state = self.play(self.start_game(map=name),
                                      line("game.state"), code=FAILED)
            self.assertEqual(answer["error"]["code"], "game-failed")
            self.assertEqual(answer["error"]["message"], message)
            self.assertIn("log", answer["error"]["details"])
            self.assertEqual(state["error"]["code"], "no-game")

        # the game reads files, and these have no changes
        run = self.start("batch", "--atomic", cwd=self.project, text="\n".join([
            line("entity.set", map="level", entity="lamp",
                 keys={"start_off": "0"}),
            self.start_game()]))
        answer = json.loads(run.stdout.splitlines()[1])
        self.assertEqual(answer["error"]["code"], "not-supported")

    def test_errors(self):
        """The game reports an error, crashes and hangs. sk4 goes on."""
        def broken(command, timeout=TIMEOUT):
            answers = self.play(
                line("game.start", timeout=timeout, cvars={"developer": "1"}),
                line("game.command", command=command),
                line("game.state"), code=FAILED)
            return answers[1]["error"], answers[2]

        # it drops to the menu
        error, state = broken("error")
        self.assertEqual((error["code"], error["message"]),
                         ("game-failed", "Testing drop error"))
        self.assertEqual((state["result"]["map"], state["result"]["playing"]),
                         (None, False))

        error, state = broken("error 1")
        self.assertEqual((error["code"], error["message"]),
                         ("game-failed", "Testing fatal error"))
        self.assertEqual(state["error"]["code"], "no-game")

        # a sanitizer reports a crash in its own way
        error, state = broken("crash")
        self.assertEqual(error["code"], "game-failed")
        self.assertLessEqual({"signal", "stack"} & set(error["details"]),
                             {"signal", "stack"})
        self.assertIn("log", error["details"])
        self.assertEqual(state["error"]["code"], "no-game")

        error, state = broken("freeze 1000", timeout=15)
        self.assertEqual(error["code"], "timeout")
        self.assertEqual(state["error"]["code"], "no-game")

    # ------------------------------------------------------------ tests

    def test_tests(self):
        begin = {"map": "level", "timeout": TIMEOUT}
        self.write_tests(
            "door.jsonl",
            "// what the trigger does",
            json.dumps({"test": "The door opens", **begin}),
            *WALK,
            "",
            json.dumps({"test": "Fails on purpose", **begin}),
            line("game.step", tics=5),
            line("game.check", entity="door", property="door.state",
                 equals="open"),
            line("game.command", command="not reached"),
            json.dumps({"test": "Crashes", **begin,
                        "cvars": {"developer": "1"}}),
            line("game.command", command="error 1"),
        )

        listed = self.result("test", "list", cwd=self.project)["tests"]
        self.assertEqual(
            [(test["file"], test["line"], test["test"]) for test in listed],
            [("tests/door.jsonl", 2, "The door opens"),
             ("tests/door.jsonl", 11, "Fails on purpose"),
             ("tests/door.jsonl", 15, "Crashes")])

        passed = self.result("test", "run", "--name", "the *",
                             cwd=self.project)
        self.assertEqual((passed["passed"], passed["failed"]), (1, 0))

        error = self.error(FAILED, "test", "run", cwd=self.project)
        self.assertEqual(error["code"], "tests-failed")
        self.assertIn("2 of 3 tests failed", error["message"])
        self.assertIn('tests/door.jsonl:13: Fails on purpose: "door.state" of '
                      '"door" is "closed", not "open"', error["message"])

        good, failed, crashed = error["details"]["tests"]
        self.assertTrue(good["passed"])
        self.assertEqual((failed["line"], failed["error"]["code"]),
                         (13, "check-failed"))
        self.assertEqual((crashed["line"], crashed["error"]["code"]),
                         (16, "game-failed"))

        folder = self.project / ".sk4/tests/tests_door/fails-on-purpose"
        state = json.loads((folder / "state.json").read_text())
        self.assertEqual(state["entity"]["name"], "door")
        self.assertIn("map level", (folder / "log.txt").read_text().lower()
                      .replace("maps/", "map "))

        # a machine without a GPU says so
        if (folder / "picture.png").exists():
            self.assertIn(str(folder / "picture.png"), failed["files"])
        else:
            self.assertIn("there is no picture",
                          failed["warnings"][-1]["message"])
        self.assertEqual(
            [file.rsplit("/", 1)[1] for file in crashed["files"]],
            ["log.txt"])

    def test_wrong_tests(self):
        def check(message, number, *lines):
            self.write_tests("a.jsonl", *lines)
            error = self.error(FAILED, "test", "run", cwd=self.project)
            self.assertEqual((error["code"], error["line"]),
                             ("invalid-file", number))
            self.assertIn(message, error["message"])

        error = self.error(FAILED, "test", "run", cwd=self.project)
        self.assertEqual(error["code"], "not-found")

        begin = '{"test": "a"}'
        check("no test has begun", 1, line("game.step"))
        check("no parameter \"mpa\"", 1, '{"test": "a", "mpa": "level"}')
        check("no operation", 3, begin, "", line("game.stp"))
        check("no parameter \"tic\"", 2, begin, line("game.step", tic=1))
        check("changes no files", 2, begin,
              line("map.create", map="b"))
        check("almost", 2, begin, '{"test": "A!"}')

    # ------------------------------------------------------------ pictures

    def test_picture(self):
        """What is drawn has no part in the game."""
        def run(draw, *more):
            answers = self.play(
                self.start_game(draw=draw, width=320, height=200), *WALK,
                line("game.get", entity="player", physics=True), *more,
                code=None)
            return [answer.get("result", answer.get("error"))
                    for answer in answers]

        unseen = run("none")
        seen = run("gl", line("game.picture", path="0.png"),
                   line("game.picture", path="1.png"))
        if seen[0].get("code") in NO_GRAPHICS:
            self.skipTest(seen[0]["message"])

        player = len(WALK) + 1
        self.assertEqual(seen[player], unseen[player])
        self.assertEqual((seen[-1]["width"], seen[-1]["height"]), (320, 200))
        first, second = ((self.project / f"{i}.png").read_bytes()
                         for i in range(2))
        self.assertTrue(first.startswith(b"\x89PNG"))
        self.assertEqual(first, second)


class DemoGameTest(DemoTest):
    def test_picture(self):
        """Both backends draw a map, and the game doesn't care."""
        project = self.create("--startMap", "game/demo_mars_city2")
        player = []

        for draw in "none", "gl", "webgpu":
            with self.subTest(draw):
                lines = [
                    line("game.start", draw=draw, width=640, height=360,
                         timeout=TIMEOUT),
                    line("game.input", forward=1, yaw=90),
                    line("game.step", tics=60),
                    line("game.get", entity="player", physics=True),
                ]
                if draw != "none":
                    lines.append(line("game.picture", path=f"{draw}.png"))

                run = self.start("batch", text="\n".join(lines), cwd=project)
                answers = [json.loads(text) for text in run.stdout.splitlines()]
                error = answers[0].get("error", {})
                if error.get("code") in NO_GRAPHICS:
                    self.skipTest(error["message"])

                self.assertEqual(run.returncode, DONE, run.stdout)
                player.append(answers[3]["result"])
                self.assertEqual(player[0], player[-1])
                if draw != "none":
                    # one color would be much smaller
                    self.assertGreater(
                        (project / f"{draw}.png").stat().st_size, 50000)


if __name__ == "__main__":
    unittest.main()
