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
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKIPPED = 77


class EditorCase(unittest.TestCase):
    """Each test has a project of its own, a copy of studio/."""

    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.project = self.folder / "studio"
        shutil.copytree(HERE / "studio", self.project)
        self.before = (self.project / "studio/maps/studio.map").read_text()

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


class EditorTest(EditorCase):
    """Look at a level and change it."""

    def test_open(self):
        self.use("expect label:Opened maps/studio.map")
        self.use("""
            type rooms
            key enter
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

            # the first escape is for the menu
            click lamp
            menu Camera > Camera @ 0.5 0.95
            expect Duplicate
            key escape
            expect no Duplicate
            expect no label:Nothing is selected. Click on something in a view or in the outliner.
            key escape
            expect label:Nothing is selected. Click on something in a view or in the outliner.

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
            key escape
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

    def test_move(self):
        """With the mouse, a key, a number and the arrows."""
        self.use("""
            size 1600 1000
            click Outliner > Entities > light
            click lamp
            drag Top > Top @ 0.734 0.1 -64 32
            expect Inspector > X = -160
            expect Inspector > Y = -32
            expect label:Move lamp by -64 -32 0
            key ctrl+Z
            expect Inspector > X = -96
            key ctrl+shift+Z
            expect Inspector > X = -160
            key ctrl+Z

            hover Top > Top @ 0.5 0.5
            key G
            key X
            key 3
            key 2
            expect label:Move lamp by 32 0 0   [32]
            key enter
            expect Inspector > X = -64
            expect Inspector > Y = 0

            # and one that is taken back leaves no step
            key G
            hover Top > Top @ 0.9 0.9
            key escape
            expect label:Taken back
            expect Inspector > X = -64
            key pageup
            expect Inspector > Z = 136
            key left
            expect Inspector > X = -72

            click Inspector > X
            key ctrl+A
            type 10
            key enter
            expect Inspector > X = 10
            key escape
            hover Top > Top @ 0.5 0.5
            key G
            expect label:Select something first
            """)

    def test_brushes(self):
        """Draw one, change it, make a room and a door."""
        self.use("""
            size 1600 1000
            click Material
            key ctrl+A
            type textures/studio/door
            key enter
            click Brush
            press Top > Top @ 0.6 0.4
            move Top > Top @ 0.8 0.7
            release
            expect Inspector > a brush of the world
            expect label:1 selected

            key 1
            hover Top > Top @ 0.5 0.5
            key S
            key X
            key 2
            key enter
            key R
            key 9
            key 0
            key enter
            expect label:Rotate a brush by 90° around Z   [90]

            key ctrl+Z
            key ctrl+Z
            menu Top > Top @ 0.7 0.55
            click Make a room of it
            expect label:6 selected
            key ctrl+Z
            key escape
            menu Top > Top @ 0.6 0.55
            expect Inspector > a brush of the world
            click Make an entity of it…
            type studio_door
            key enter
            expect Inspector > classname = studio_door
            menu Top > Top @ 0.7 0.55
            click Give brushes to the world
            expect Inspector > a brush of the world
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count('"studio_door"'), 1)
        self.assertIn("textures/studio/door", text)

    def test_faces(self):
        """Give a face a look, go on with it over an edge, and move a wall."""
        self.use("""
            size 1600 1000
            key 5
            click Camera > Camera @ 0.8 0.5
            expect Inspector > a face
            click Inspector > Degrees
            key ctrl+A
            type 90
            key enter
            expect Inspector > Degrees = 90
            click Inspector > Copy

            # around the corner, down to the floor
            ctrl+click Camera > Camera @ 0.5 0.95
            expect label:textures/studio/panel
            expect no label:textures/studio/floor
            key ctrl+Z
            expect label:textures/studio/floor
            key ctrl+V
            expect label:textures/studio/panel

            click Inspector > Fit
            expect label:Fit the texture of a face
            key right
            expect label:Move the texture of a face by 8 0

            key escape
            click Camera > Camera @ 0.8 0.5
            shift+click Camera > Camera @ 0.5 0.95
            expect Inspector > 2 surfaces
            menu Camera > Camera @ 0.5 0.95
            click Align to the last face
            expect label:Go on with the texture on a face

            key delete
            expect label:That needs whole brushes, not faces: the menu selects them
            menu Camera > Camera @ 0.5 0.95
            click Select whole brushes
            expect Inspector > 2 brushes of the world
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("textures/studio/floor"), self.before.count(
            "textures/studio/floor") - 1)

    def test_move_a_face(self):
        self.use("""
            size 1600 1000
            key 5
            click Camera > Camera @ 0.8 0.5
            press Camera > Camera @ 0.8 0.5
            move Camera > Camera @ 0.77 0.5
            release

            key ctrl+Z
            hover Camera > Camera @ 0.8 0.5
            key G
            key 1
            key 6
            key enter
            expect label:Move a face by -16 0 0   [16]
            key R
            expect label:A face can be moved, and nothing else
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        changed = [line for line in text.splitlines()
                   if line not in self.before.splitlines()]
        self.assertEqual(len(changed), 1, changed)

    def test_points(self):
        """Move an edge of a new brush, and more than it can take."""
        self.use("""
            size 1600 1000
            click Brush
            press Top > Top @ 0.6 0.4
            move Top > Top @ 0.8 0.7
            release
            key 6
            click Top > Top @ 0.8 0.7
            key right
            expect label:Move 2 points by 8 0 0
            key ctrl+Z

            click Top > Top @ 0.8 0.7
            key G
            key X
            key 1
            key 6
            key enter
            expect label:Move 2 points by 16 0 0   [16]
            key R
            expect label:Points can be moved, and nothing else
            key delete
            expect label:Points can only be moved. Esc lets go of them

            # across the brush, that is no shape for one
            key G
            key X
            key -
            key 9
            key 0
            key 0
            key enter
            expect Inspector > a brush of the world

            # the first escape is for the points
            key escape
            expect label:1 selected
            key escape
            expect no Selected
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("// primitive"), self.before.count("// primitive") + 1)

    def test_cut(self):
        self.use("""
            size 1600 1000
            click Brush
            press Top > Top @ 0.6 0.4
            move Top > Top @ 0.8 0.7
            release

            key 7
            press Top > Top @ 0.7 0.3
            move Top > Top @ 0.7 0.35
            release
            expect label:Cut a brush
            expect Inspector > 2 brushes of the world

            click Left
            press Top > Top @ 0.5 0.5
            move Top > Top @ 0.9 0.5
            release
            expect label:Cut 2 brushes
            expect Inspector > 2 brushes of the world

            press Top > Top @ 0.1 0.1
            move Top > Top @ 0.1 0.2
            expect label:The line goes past the brushes
            release
            expect Inspector > 2 brushes of the world
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("// primitive"), self.before.count("// primitive") + 2)

    def test_patches(self):
        """Draw a bevel, close it, and give a cylinder more points."""
        self.use("""
            size 1600 1000
            key 4
            click Shape
            click Bevel
            press Top > Top @ 0.6 0.4
            move Top > Top @ 0.8 0.7
            release
            expect Inspector > a patch of the world
            expect Inspector > Columns = 3
            click Inspector > Cap
            click Inspector > Flip
            expect label:Flip a patch

            click Shape
            click Cylinder
            press Front > Front @ 0.5 0.6
            move Front > Front @ 0.7 0.4
            release
            expect Inspector > Columns = 9
            click Inspector > Columns
            key ctrl+A
            type 13
            key enter
            expect Inspector > Columns = 13
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("patchDef"), self.before.count("patchDef") + 4)

    def test_outliner_moves_flat_views(self):
        self.use("""
            size 1600 1000
            click Outliner > Entities > light
            click lamp_blue
            key escape
            click Top > Top @ 0.5 0.5
            expect Inspector > lamp_blue
            """)

    def test_add_and_delete(self):
        self.use("""
            size 1600 1000
            click Add
            click Light
            expect Outliner > Entities > light_1
            key shift+D
            expect Outliner > Entities > light_2
            key delete
            expect no Outliner > Entities > light_2
            key ctrl+Z
            expect Outliner > Entities > light_2

            # with nothing selected it is as deep as the last thing was, and
            # not in the middle of a level that goes far down
            click Outliner > Entities > lamp_blue
            click Inspector > Z
            key ctrl+A
            type -60000
            key enter
            click Outliner > Entities > lamp
            key escape
            menu Top > Top @ 0.7 0.5
            click Light
            expect Inspector > Z = 128
            key ctrl+Z
            key ctrl+Z

            # what was done, and back to before all of it
            click Edit
            click History
            click As it was opened
            expect no Outliner > Entities > light_1
            """)

    def test_keys_are_listed(self):
        self.use("""
            key F1
            expect Keys > Duplicate, delete
            key escape
            expect no Keys
            """)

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


class AssetsTest(EditorCase):
    """The asset browser."""

    def test_find(self):
        """By kind, folder and name, in a view that comes back."""
        self.use("""
            size 1600 1000
            key B
            finish
            expect no Front
            expect no Top
            expect Assets > textures/studio/panel
            expect no Assets > test_smoke
            click Folders > models
            expect no Assets > textures/studio/panel
            expect Assets > models/test/figure

            click Folders > All
            click Assets > Search
            type studio
            expect label:3
            type nothing like it
            expect label:0

            click Kind > Particles
            click Assets > Search
            key ctrl+A
            key delete
            finish
            expect label:1
            expect Assets > test_smoke
            click Kind > Models
            finish
            click Assets > Assets > figure
            expect label:12 x 20 x 74, 48 tris

            hover Camera > Camera
            key B
            expect Front
            expect Top
            expect no Folders
            """)

    def test_long_folder(self):
        """Folders change while the window shows them. For ASan."""
        name = "textures/a_folder_with_a_long_name/panel"
        (self.project / "studio/materials/long.mtr").write_text(
            f"{name} {{ diffusemap textures/studio/panel.jpg }}\n")
        self.use(f"""
            size 1600 1000
            key B
            click Folders > textures
            key right
            finish
            click Folders > a_folder_with_a_long_name
            expect Assets > {name}
            """)

    def test_unusable(self):
        """What no level can have is only there when somebody asks."""
        self.use("""
            size 1600 1000
            key B
            click Kind > Entities
            click Assets > Search
            type ammo_
            finish
            expect label:0
            click Unusable
            expect Assets > ammo_types
            """)

    def test_show(self):
        """What a selected thing is made of."""
        self.use("""
            size 1600 1000
            areas x0.7(0,5)
            click Camera > Camera @ 0.5 0.95
            areas x0.5(4,8)
            key shift+B
            finish
            expect label:textures/studio/panel
            click Outliner > Entities > studio_door
            click Outliner > Entities > door
            click Edit
            click Show in assets
            finish
            expect label:studio_door
            expect Assets > studio_door_slow
            """)

    def test_paint(self):
        """The one that is chosen is for the next brush, too."""
        text = (self.project / "studio/maps/studio.map").read_text()
        before = text.count("textures/studio/door")
        self.use("""
            size 1600 1000
            areas x0.5(0,x0.6(8,5))
            finish
            click Assets > textures/studio/door
            expect Material = textures/studio/door
            click Camera > Camera @ 0.5 0.95
            expect Inspector > a brush of the world
            click Assets > Paint
            key ctrl+Z
            double click Assets > textures/studio/door
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("textures/studio/door"), before + 6)


    BESIDE = """
            size 1600 1000
            areas x0.5(0,x0.5(8,y0.5(4,5)))
            finish"""

    def test_drag(self):
        """Out of the browser it stands on the floor, as one step."""
        self.use(self.BESIDE + """
            click Kind > Models
            finish
            press Assets > figure
            move Assets > Search
            expect group:Carried
            move Camera > Camera @ 0.5 0.9
            expect no group:Carried
            expect label:Add figure
            move Camera > Camera @ 0.5 0.8
            release
            expect Outliner > Entities > func_animate_1
            expect Inspector > model = figure
            expect Inspector > Z = 0
            key ctrl+Z
            expect no Inspector > model
            key ctrl+shift+Z

            # taken back, and let go where nothing is
            press Assets > figure
            move Camera > Camera @ 0.5 0.8
            key escape
            expect label:Taken back
            move Camera > Camera @ 0.5 0.7
            release
            press Assets > figure
            move Camera > Camera @ 0.5 0.8
            move Assets > Search
            release
            expect no Outliner > Entities > func_animate_2
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("func_animate_"), 1)

    def test_place(self):
        """By the button, by a double click, and a door out of a brush."""
        self.use(self.BESIDE + """
            click Kind > Particles
            finish
            click Assets > Assets > test_smoke
            click Assets > Place
            expect Inspector > model = test_smoke.prt
            click Kind > Entities
            finish
            click Assets > Search
            type light
            finish
            double click Assets > light
            expect Inspector > classname = light

            key escape
            click Assets > Search
            key ctrl+A
            type studio_door_slow
            finish
            double click Assets > studio_door_slow
            expect label:Select the brushes that are to be a studio_door_slow
            click Camera > Camera @ 0.5 0.95
            click Assets > Make it
            expect Inspector > classname = studio_door_slow
            """)

    def test_take(self):
        """A key takes what is chosen, if it names such a thing."""
        self.use(self.BESIDE + """
            click Kind > Models
            finish
            click Assets > figure
            click Assets > Place
            expect no Inspector > Take asset for model
            click Assets > models/normals.ase
            click Inspector > Take asset for model
            expect Inspector > model = models/normals.ase
            key ctrl+Z
            click Kind > Particles
            finish
            click Assets > test_smoke
            click Inspector > Take asset for model
            expect Inspector > model = test_smoke.prt
            click Kind > Materials
            finish
            click Assets > textures/studio/door
            expect no Inspector > Take asset for model
            """)

    def test_drop_material(self):
        """On one brush, or on all that are selected."""
        map_path = self.project / "studio/maps/studio.map"
        before = map_path.read_text().count("textures/studio/door")
        self.use(self.BESIDE + """
            press Assets > textures/studio/door
            move Camera > Camera @ 0.5 0.95
            release
            expect label:Paint with textures/studio/door
            key ctrl+S
            """)
        self.assertEqual(map_path.read_text().count("textures/studio/door"),
                         before + 6)

    def test_drop_material_on_a_face(self):
        self.use(self.BESIDE + """
            key 5
            press Assets > textures/studio/door
            move Camera > Camera @ 0.5 0.95
            release
            expect label:Paint with textures/studio/door
            click Camera > Camera @ 0.5 0.95
            expect Material = textures/studio/door
            key ctrl+S
            """)
        text = (self.project / "studio/maps/studio.map").read_text()
        self.assertEqual(text.count("textures/studio/door"),
                         self.before.count("textures/studio/door") + 1)


class SafetyTest(EditorCase):
    """What isn't saved is not lost, and what others have saved neither."""

    CHANGE = "click Add\nclick Light\n"
    MAP = "studio/maps/studio.map"

    def write_theirs(self):
        path = self.project / self.MAP
        path.write_text(path.read_text().replace('"lamp_blue"', '"lamp_theirs"'))

    def use_with_others(self, before, after):
        """Somebody writes the map between two parts of a script."""
        reached = self.folder / "reached.json"
        run = subprocess.Popen(
            [EDITOR, "studio", "--script", "-", "--data", HERE.parent / "data",
             "--project", self.project],
            stdin=subprocess.PIPE, stderr=subprocess.PIPE, text=True, cwd=self.folder)
        run.stdin.write(textwrap.dedent(before) + f"\ntree {reached}\n")
        run.stdin.flush()

        end = time.monotonic() + 60
        while not reached.exists() and run.poll() is None and time.monotonic() < end:
            time.sleep(0.05)
        self.write_theirs()
        _, errors = run.communicate(textwrap.dedent(after), timeout=60)
        self.assertEqual((run.returncode, errors), (0, ""))

    def test_quit_asks(self):
        self.use("""
            click Add
            click Light
            key ctrl+Q
            expect Save before you go?
            click Cancel
            expect Outliner > Entities > light_1
            key ctrl+Q
            click Save
            """)
        self.assertIn("light_1", (self.project / self.MAP).read_text())

    def test_recovery(self):
        """An end without saving is what a crash looks like."""
        self.use(self.CHANGE + "wait 11")
        self.assertNotIn("light_1", (self.project / self.MAP).read_text())
        self.use("""
            click Take them back
            click Outliner > Entities > light
            expect Outliner > Entities > light_1
            expect label:maps/studio.map *
            key ctrl+S
            """)
        self.assertIn("light_1", (self.project / self.MAP).read_text())
        self.use("expect no Take them back")

        self.use(self.CHANGE + "wait 11")
        self.use("click Throw them away\nexpect Outliner")
        self.use("expect no Throw them away")

    def test_others_have_written(self):
        self.use_with_others("", """
            wait 3
            click Outliner > Entities > light
            expect Outliner > Entities > lamp_theirs
            expect no Take theirs
            """)

    def test_conflict(self):
        self.use_with_others(self.CHANGE, """
            wait 3
            key ctrl+S
            expect Take theirs
            click Take theirs
            key escape
            expect Outliner > Entities > lamp_theirs
            expect no Outliner > Entities > light_1
            """)
        self.assertNotIn("light_1", (self.project / self.MAP).read_text())

    def test_keep_mine(self):
        self.use_with_others(self.CHANGE, """
            wait 3
            click Keep mine
            key ctrl+S
            expect label:Saved maps/studio.map
            """)
        text = (self.project / self.MAP).read_text()
        self.assertIn("light_1", text)
        self.assertNotIn("lamp_theirs", text)


@unittest.skipUnless(shutil.which("sk4", path=os.path.dirname(os.path.abspath(sys.argv[1]))),
                     "no sk4 beside the editor")
class JobsTest(EditorCase):
    """What sk4 does for the editor."""

    def test_compile(self):
        self.use("""
            key F7
            finish
            expect label:Compiling is done
            """)
        self.assertTrue((self.project / "studio/maps/studio.proc").exists())

    def test_leak(self):
        """A wall less: the compiler says where it leaks."""
        self.use("""
            size 1600 1000
            areas x0.7(0,6)
            click Camera > Camera @ 0.5 0.95
            key delete
            key F7
            finish
            expect label:the map leaks, so nothing was compiled
            expect label:1 error, 0 warnings
            click start: the map leaks, so nothing was compiled
            expect label:1 selected
            """)

    def test_check(self):
        self.use("""
            click Outliner > Entities > light
            click lamp
            click Inspector > classname
            key ctrl+A
            type nonsense
            key enter
            click Problems > Check
            expect label:0 errors, 1 warning
            """)


if __name__ == "__main__":
    EDITOR = os.path.abspath(sys.argv.pop(1))
    probe = subprocess.run([EDITOR, "--script", os.devnull],
                           capture_output=True, text=True)
    if probe.returncode == SKIPPED:
        print(probe.stderr)
        sys.exit(SKIPPED)
    unittest.main()
