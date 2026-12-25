"""sk4 as a process, for the tests of this folder.

A test is started as `<test>.py <sk4> [unittest arguments]`. It looks at what a
program would see: stdout, which has the answer and nothing else, the exit
code, and stderr.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "data"
SK4 = Path(sys.argv.pop(1)).resolve()

DONE, FAILED, CALLED_WRONG, ENGINE_BROKE = range(4)


class Sk4Test(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory()
        cls.root = Path(cls.temporary.name).resolve()
        cls.data = cls.root / "data"
        shutil.copytree(DATA, cls.data)

        # a pk4 as other tools make it, with entries for folders
        with zipfile.ZipFile(cls.data / "base/extra.pk4", "w") as pak:
            pak.writestr("packed/", "")
            pak.writestr("packed/deep/", "")
            pak.writestr("packed/deep/cafe.txt",
                         "caf\xe9".encode("latin-1"))
            pak.writestr("packed/image.bin", b"\0\1\2")
            pak.writestr("maps/rooms.map", "hidden by the loose file")

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def setUp(self):
        # an empty folder to work in, and nothing of the user's
        self.folder = Path(tempfile.mkdtemp(dir=self.root))
        self.environment = {
            **{name: value for name, value in os.environ.items()
               if name != "SKTECH4_DATA"},
            "HOME": str(self.folder / "home"),
            "XDG_CONFIG_HOME": str(self.folder / "config"),
        }

    def start(self, *arguments, text="", cwd=None, data=True,
              sk4=SK4):
        command = [sk4, *arguments]
        if data:
            command[1:1] = ["--data", self.data]
        return subprocess.run(
            command, input=text, cwd=cwd or self.folder, env=self.environment,
            capture_output=True, encoding="utf-8", timeout=60)

    def answer(self, *arguments, code=DONE, **options):
        """The one JSON object that is all of stdout."""
        run = self.start(*arguments, **options)

        self.assertEqual(run.returncode, code, run.stdout + run.stderr)
        self.assertEqual(run.stdout.count("\n"), 1, run.stdout)
        answer = json.loads(run.stdout)
        self.assertEqual(answer["ok"], code == DONE)
        self.assertIsInstance(answer["warnings"], list)
        return answer

    def result(self, *arguments, **options):
        return self.answer(*arguments, **options)["result"]

    def error(self, code, *arguments, **options):
        return self.answer(*arguments, code=code, **options)["error"]

    def create(self, *options):
        project = self.folder / "My Project"
        dry = self.result("project", "create", project, *options, "--dry-run",
                          data=False)
        self.assertEqual([file["path"] for file in dry["files"]][0],
                         "project.json")
        self.assertFalse((project / "project.json").exists())

        self.result("project", "create", project, *options, data=False)
        return project


@unittest.skipUnless("SKTECH4_DATA" in os.environ, "SKTECH4_DATA is not set")
class DemoTest(Sk4Test):
    """The same on the data of the demo, or of the game."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.data = Path(os.environ["SKTECH4_DATA"]).expanduser()
