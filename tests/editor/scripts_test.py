#!/usr/bin/env python3
"""Use the whole editor by its robot, on levels of our own.

    scripts_test.py <sktech4-editor> [unittest arguments]

Exits with 77 if there is no GPU.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKIPPED = 77


class EditorTest(unittest.TestCase):
    """Each test has a project of its own, a copy of studio/."""

    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.project = self.folder / "studio"
        shutil.copytree(HERE / "studio", self.project)

    def start(self, script, map_name="studio"):
        return subprocess.run(
            [EDITOR, *filter(None, [map_name]), "--script", "-",
             "--data", HERE.parent / "data", "--project", self.project],
            input=textwrap.dedent(script).strip(), capture_output=True, text=True, timeout=120,
            cwd=self.folder)

    def use(self, script, map_name="studio"):
        """Every line has to work."""
        run = self.start(script, map_name)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stderr, "")

    def test_open(self):
        self.use("expect label:Opened maps/studio.map")
        self.use("""
            click Search
            type rooms
            click maps/rooms.map
            expect label:Opened maps/rooms.map
            """, map_name="")

        run = self.start("", "nowhere")
        self.assertEqual(run.returncode, 1)
        self.assertIn("nowhere", run.stderr)

    def test_views(self):
        self.use("""
            expect Camera > Lit
            click Lit
            click Wire
            click Front > Shows
            click Side
            expect Side
            expect no Front
            key ]
            expect label:Grid 16
            key [
            key [
            expect label:Grid 4
            """)

    def test_select(self):
        """By the list, by a click, and by a box."""
        self.use("""
            click Outliner > Entities > light
            click lamp
            expect Inspector > lamp
            ctrl+click lamp_blue
            expect label:2 selected
            key escape
            expect no Selected

            click Outliner > Search
            type door
            expect Outliner > Entities > door
            expect no Outliner > Entities > lamp

            # from above, the lamp is up and to the right of the start
            size 1000 800
            areas x0.7(1,5)
            click Top > Top @ 0.66 0.334
            expect Inspector > lamp
            click Top > Top @ 0.6 0.6
            expect no Inspector > lamp
            press Top > Top @ 0.6 0.25
            move Top > Top @ 0.75 0.4
            release
            expect Inspector > lamp

            areas x0.7(0,5)
            click Camera > Camera @ 0.5 0.95
            expect Inspector > a brush of the world
            """)

    def test_change_keys(self):
        self.use("""
            click Outliner > Entities > light
            click lamp
            ctrl+click lamp_blue
            click Inspector > light_radius
            key ctrl+A
            type 96 96 96
            key enter
            expect label:Set light_radius
            click lamp_blue
            expect Inspector > light_radius = 96 96 96
            click Inspector > Remove light_radius
            expect no Inspector > Remove light_radius
            key ctrl+Z
            expect Inspector > light_radius = 96 96 96
            key ctrl+S
            expect label:Saved maps/studio.map

            # what a class has is a hint, and is set by typing
            click Outliner > Entities > studio_door
            click Outliner > Entities > door
            click Inspector > speed
            type 55
            key enter
            click Inspector > locked
            expect Inspector > Remove speed
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count('"light_radius" "96 96 96"'), 2)
        self.assertNotIn('"speed" "55"', text)

    def test_expect(self):
        """The robot tells what it doesn't find."""
        run = self.start("expect Nothing like this")
        self.assertEqual(run.returncode, 1)
        self.assertIn("-:1: there is no Nothing like this", run.stderr)

    def test_level_is_drawn(self):
        """A room is no longer dark when its light is on the way."""
        try:
            from PIL import Image, ImageStat
        except ImportError:
            self.skipTest("no Pillow")

        self.use("""
            areas 0
            size 640 480
            picture even.png
            click Lit
            picture lit.png
            click Wire
            picture wire.png
            """)
        light = {}
        for name in "even", "lit", "wire":
            with Image.open(self.folder / f"{name}.png") as picture:
                middle = picture.convert("L").crop((0, 100, 640, 440))
                light[name] = ImageStat.Stat(middle).mean[0]

        self.assertGreater(light["even"], light["lit"])
        self.assertGreater(light["lit"], light["wire"])


if __name__ == "__main__":
    EDITOR = os.path.abspath(sys.argv.pop(1))
    probe = subprocess.run([EDITOR, "--script", os.devnull],
                           capture_output=True, text=True)
    if probe.returncode == SKIPPED:
        print(probe.stderr)
        sys.exit(SKIPPED)
    unittest.main()
