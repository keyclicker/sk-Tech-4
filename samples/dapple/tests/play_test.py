#!/usr/bin/env python3
"""Play the whole game with the mouse, without a window or a GPU.

usage: play_test.py <sk4>
"""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
ENGINE = PROJECT.parent.parent      # has an empty base folder, as sk4 wants one
SK4 = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else None


class Game:
    """A `sk4 batch` that plays"""

    def __init__(self, home, start_map, **options):
        self.home = Path(home)
        environment = {**os.environ, "HOME": home, "SKTECH4_DATA": str(ENGINE),
            "XDG_CONFIG_HOME": home}
        self.log = open(self.home / "log.txt", "w+")
        self.batch = subprocess.Popen(
            [SK4, "--project", PROJECT, "batch"], env=environment,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.log,
            encoding="utf-8")
        self.ask("game.start", map=start_map, **options)

    def close(self):
        self.batch.stdin.close()
        self.batch.wait(60)
        self.batch.stdout.close()
        self.log.close()

    def ask(self, operation, **parameters):
        print(json.dumps({"operation": operation, "parameters": parameters}),
            file=self.batch.stdin, flush=True)
        line = self.batch.stdout.readline()
        assert line, "sk4 has ended"
        answer = json.loads(line)
        assert answer["ok"], answer
        return answer["result"]

    def state(self):
        return self.ask("game.state")

    def step(self, tics):
        return self.ask("game.step", tics=tics)

    def run(self, command):
        self.ask("game.command", command=command)

    # the mouse

    def point(self, place, is_down):
        self.run(f"dapplePointer {place[0]} {place[1]} {int(is_down)}")
        self.step(1)

    def drag(self, start, end, steps=12):
        self.point(start, False)
        for i in range(steps + 1):
            self.point([a + (b - a) * i / steps for a, b in zip(start, end)],
                True)
        self.point(end, False)

    def drag_sun(self, time):
        state = self.state()
        self.drag(state["sunScreen"], on_path(state["sunPath"], time))

    def drag_piece(self, name, x, y):
        """As far as the cell is from the one it stands on"""
        state = self.state()
        piece = next(p for p in state["pieces"] if p["name"] == name)
        cells, size = state["cells"], state["size"]
        old = cells[piece["cell"][1] * size + piece["cell"][0]]
        new = cells[y * size + x]
        start = piece["screen"]
        self.drag(start, [s + n - o for s, o, n in zip(start, old, new)])

        cell = next(p for p in self.state()["pieces"]
            if p["name"] == name)["cell"]
        assert cell == [x, y], f"{name} is at {cell}, not at {x} {y}"

    def solve(self):
        for step in self.state()["solution"].split("; "):
            name, *where = step.split()
            if name == "sun":
                self.drag_sun(float(where[0]))
            else:
                self.drag_piece(name, *map(int, where))


def on_path(path, time):
    at = time * (len(path) - 1)
    first = min(int(at), len(path) - 2)
    return [a + (b - a) * (at - first)
        for a, b in zip(path[first], path[first + 1])]


class PlayTest(unittest.TestCase):
    def play(self, start_map):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        game = Game(home.name, start_map)
        self.addCleanup(game.close)
        return game

    def test_all_levels(self):
        game = self.play("garden_0")
        last = game.state()["levels"] - 1

        for level in range(last):
            with self.subTest(level=level):
                state = game.step(60)
                self.assertEqual(state["level"], level)
                self.assertLess(state["happy"], state["wishes"])

                game.solve()
                state = game.step(40)
                self.assertTrue(state["won"], state)
                game.step(200)
        self.assertEqual(game.state()["level"], last)

    def test_undo_and_restart(self):
        game = self.play("garden_7")
        before = game.step(60)

        game.drag_piece("pot_1", 3, 0)
        game.drag_sun(0.3)
        self.assertAlmostEqual(game.state()["sun"], 0.3, delta=0.03)

        game.run("dappleUndo")
        state = game.step(1)
        self.assertEqual(state["sun"], before["sun"])
        self.assertNotEqual(state["pieces"], before["pieces"])

        # going back is a step as well
        game.run("dappleRestart")
        state = game.step(1)
        self.assertEqual(state["pieces"], before["pieces"])
        self.assertTrue(state["canUndo"])
        game.run("dappleUndo")
        self.assertNotEqual(game.step(1)["pieces"], before["pieces"])

    def test_a_piece_goes_around_others_and_stays_on_the_board(self):
        game = self.play("garden_7")
        game.step(60)
        state = game.state()
        sheep = next(p for p in state["pieces"] if p["name"] == "sheep_1")

        # far off the island, and onto a cell that is taken
        for target in ([0.99, 0.5], state["cells"][2 * 5 + 1]):
            game.drag(sheep["screen"], target)
            state = game.state()
            cells = [tuple(p["cell"]) for p in state["pieces"]]
            self.assertEqual(len(set(cells)), len(cells))
            for x, y in cells:
                self.assertTrue(0 <= x < 5 and 0 <= y < 5)
            sheep = next(p for p in state["pieces"] if p["name"] == "sheep_1")


if __name__ == "__main__":
    unittest.main()
