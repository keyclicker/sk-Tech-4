#!/usr/bin/env python3
"""Run sk4 the way people and programs do, on the content of tests/data.

    cli_test.py <sk4> [unittest arguments]

A test looks at what a program would see: stdout, which has the answer and
nothing else, the exit code, and stderr.
"""

import json
import os
import pty
import shutil
import signal
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "data"
SK4 = Path(sys.argv.pop(1)).resolve()

DONE, FAILED, CALLED_WRONG, ENGINE_BROKE = range(4)


class CliTest(unittest.TestCase):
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

    def start(self, *arguments, text="", cwd=None, data=True):
        command = [SK4, *arguments]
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

    # ------------------------------------------------------------ files

    def test_list(self):
        top = self.result("file", "list")
        self.assertIn("maps", top["folders"])
        self.assertIn("packed", top["folders"])
        self.assertIn("default.cfg", top["files"])
        self.assertNotIn("packed", top["files"])

        maps = self.result("file", "list", "maps/", "--extension", "map")
        self.assertEqual(maps["files"], ["maps/classes.map", "maps/rooms.map"])

        packed = self.result("file", "list", "packed", "--recursive")
        self.assertEqual(sorted(packed["files"]),
                         ["packed/deep/cafe.txt", "packed/image.bin"])

        missing = self.error(FAILED, "file", "list", "nix")
        self.assertEqual(missing["code"], "not-found")

    def test_find(self):
        def find(pattern):
            return self.result("file", "find", pattern)["files"]

        self.assertEqual(find("ROOMS.*"), ["maps/rooms.map",
                                           "maps/rooms.script"])
        self.assertEqual(find("packed/*.txt"), ["packed/deep/cafe.txt"])
        self.assertEqual(find("*.ma"), [])
        self.assertIn("def/test.def", find("*"))

    def test_read(self):
        loose = self.result("file", "read", "maps/rooms.map")
        self.assertEqual(loose["source"], {
            "type": "loose", "path": str(self.data / "base/maps/rooms.map")})
        self.assertEqual(loose["text"].encode("latin-1"),
                         (self.data / "base/maps/rooms.map").read_bytes())

        packed = self.result("file", "read", "packed/deep/cafe.txt")
        self.assertEqual(packed["source"], {
            "type": "pk4", "path": str(self.data / "base/extra.pk4")})
        self.assertEqual(packed["text"], "caf\xe9")
        self.assertEqual(packed["size"], 4)

        binary = self.result("file", "read", "packed/image.bin")
        self.assertTrue(binary["binary"])
        self.assertNotIn("text", binary)

        for path in "nix", "../secret", "maps":
            self.error(FAILED, "file", "read", path)

    def test_text(self):
        run = self.start("file", "read", "packed/deep/cafe.txt",
                         "--output", "text")
        self.assertEqual(run.stdout, "caf\xe9\n")

        run = self.start("file", "read", "nix", "--output=text")
        self.assertEqual((run.returncode, run.stdout), (FAILED, ""))
        self.assertEqual(run.stderr,
                         "sk4: there is no file nix\n"
                         "     `sk4 file find <pattern>` looks for one\n")

    def test_terminal(self):
        """On a terminal it is text."""
        ours, theirs = pty.openpty()
        subprocess.run([SK4, "--data", self.data, "file", "find", "rooms.*"],
                       stdout=theirs, stderr=subprocess.DEVNULL,
                       env=self.environment, check=True)
        self.assertEqual(os.read(ours, 1000),
                         b"maps/rooms.map\r\nmaps/rooms.script\r\n")
        os.close(ours)
        os.close(theirs)

    # ------------------------------------------------------------ calls

    def test_streams(self):
        """What the engine prints is in stderr, for those who ask for it."""
        run = self.start("file", "find", "rooms.map")
        self.assertEqual(run.stderr, "")

        run = self.start("file", "find", "rooms.map", "--verbose")
        self.assertIn("Initializing File System", run.stderr)
        self.assertNotIn("Initializing", run.stdout)

    def test_warnings(self):
        """They are in the answer, and beside a text."""
        data = self.folder / "data"
        (data / "base").mkdir(parents=True)
        (data / "base/default.cfg").write_text("// empty")
        (data / "base/broken.pk4").write_text("no zip")
        call = ["file", "find", "default.cfg", "--data", data]

        warning, = self.answer(*call, data=False)["warnings"]
        run = self.start(*call, "--output", "text", data=False)
        self.assertEqual(run.stdout, "default.cfg\n")
        self.assertEqual(run.stderr,
                         f"sk4: warning: {warning['message']}\n")

    def test_called_wrong(self):
        for code, *arguments in (
            ("unknown-operation", "nix"),
            ("unknown-operation", "file", "nix"),
            ("unknown-operation", "describe", "file.nix"),
            ("invalid-parameter", "file", "read"),
            ("invalid-parameter", "file", "read", "a", "b"),
            ("invalid-parameter", "file", "read", "a", "--nix", "b"),
            ("invalid-parameter", "file", "read", "--path"),
            ("invalid-parameter", "file", "read", "a", "--path", "b"),
            ("invalid-parameter", "file", "list", "--recursive=maybe"),
            ("invalid-parameter", "project", "run", "--timeout", "soon"),
            ("invalid-parameter", "file", "read", "a", "--json", "{}"),
            ("invalid-parameter", "file", "read", "--json", "[]"),
            ("invalid-parameter", "batch", "now"),
            ("invalid-parameter", "file", "list", "--dry-run"),
            ("invalid-parameter", "file", "write", "a", "b", "--atomic"),
            ("bad-json", "file", "read", "--json", "{"),
        ):
            with self.subTest(arguments):
                error = self.error(CALLED_WRONG, *arguments)
                self.assertEqual(error["code"], code)
        run = self.start("file", "list", "--output", "xml")
        self.assertEqual(run.returncode, CALLED_WRONG)

    def test_json_parameters(self):
        parameters = json.dumps({"path": "packed/deep/cafe.txt"})

        for options in ({"text": parameters}, {}):
            source = "-" if options else parameters
            self.assertEqual(
                self.result("file", "read", "--json", source, **options)["size"],
                4)

    def test_help(self):
        for words, expected in (
            ([], "project create"),
            (["file"], "file read"),
            (["file", "read"], "usage: sk4 file read <path>"),
            (["project", "run"], "--headless"),
        ):
            run = self.start(*words, "--help", data=False)
            self.assertEqual((run.returncode, run.stderr), (DONE, ""))
            self.assertIn(expected, run.stdout)

    def test_describe(self):
        table = self.result("describe", data=False)
        names = [operation["name"] for operation in table["operations"]]
        self.assertIn("file.read", names)
        self.assertIn("not-found", [error["code"] for error in table["errors"]])

        one = self.result("describe", "file.read", data=False)
        self.assertEqual(one["parameters"]["required"], ["path"])
        self.assertEqual(one["needs"], "files")
        self.assertFalse(one["changes"])

    def test_batch(self):
        lines = [
            json.dumps({"operation": "file.read",
                        "parameters": {"path": "packed/deep/cafe.txt"}}),
            "{ broken",
            json.dumps({"operation": "nix"}),
            json.dumps({"operation": "file.read"}),
            "",
            json.dumps({"operation": "file.find", "more": 1}),
            json.dumps({"operation": "file.find",
                        "parameters": {"pattern": "rooms.map"}}),
        ]
        run = self.start("batch", text="\n".join(lines))
        answers = [json.loads(line) for line in run.stdout.splitlines()]

        self.assertEqual(
            [answer.get("error", {}).get("code") for answer in answers],
            [None, "bad-json", "unknown-operation", "invalid-parameter",
             "bad-json", "invalid-parameter", None])
        self.assertEqual(answers[-1]["result"]["files"], ["maps/rooms.map"])
        self.assertEqual(run.returncode, FAILED)

        self.assertEqual(self.start("batch", text=lines[0]).returncode, DONE)
        self.assertEqual(self.start("batch").stdout, "")

    # ------------------------------------------------------------ data

    def test_data(self):
        def data():
            return self.result("engine", "info", data=False)["data"]

        error = self.error(FAILED, "file", "list", data=False)
        self.assertEqual(error["code"], "no-data")
        self.assertEqual(data()["error"]["code"], "no-data")

        configuration = self.folder / "config/sktech4/sk4.json"
        configuration.parent.mkdir(parents=True)
        configuration.write_text(json.dumps({"data": str(self.data)}))
        self.assertEqual(
            data(), {"path": str(self.data), "from": "configuration"})
        self.result("file", "list", data=False)

        # the environment is stronger, and a folder without a game is none
        self.environment["SKTECH4_DATA"] = str(self.folder)
        self.assertEqual(data()["from"], "SKTECH4_DATA")
        self.assertEqual(data()["error"]["code"], "no-data")

        del self.environment["SKTECH4_DATA"]
        configuration.write_text("{\n\n]")
        error = self.error(FAILED, "file", "list", data=False)
        self.assertEqual((error["code"], error["file"], error["line"]),
                         ("invalid-file", str(configuration), 3))

    # ------------------------------------------------------------ projects

    def create(self, *options):
        project = self.folder / "My Project"
        dry = self.result("project", "create", project, *options, "--dry-run",
                          data=False)
        self.assertEqual([file["path"] for file in dry["files"]][0],
                         "project.json")
        self.assertFalse((project / "project.json").exists())

        self.result("project", "create", project, *options, data=False)
        return project

    def test_project(self):
        project = self.create("--startMap", "rooms")
        expected = {"name": "My Project", "game": "base",
                    "content": "my_project", "startMap": "rooms"}
        self.assertEqual(json.loads((project / "project.json").read_text()),
                         expected)
        self.assertNotIn(str(self.data), (project / "project.json").read_text())

        ignored = project / ".gitignore"
        self.assertEqual(ignored.read_text(), ".sk4/\n")

        # found from a folder in it, or named
        content = project / "my_project"
        for options in ({"cwd": content}, {}):
            arguments = [] if options else ["--project", project]
            self.assertEqual(
                self.result("project", "info", *arguments, **options),
                {"path": str(project), **expected})

        error = self.error(FAILED, "project", "info")
        self.assertEqual(error["code"], "no-project")
        error = self.error(FAILED, "project", "create", project)
        self.assertEqual(error["code"], "already-exists")

        # its files lie over those of the game
        (content / "maps").mkdir()
        (content / "maps/rooms.map").write_text("mine")
        rooms = self.result("file", "read", "maps/rooms.map", cwd=project)
        self.assertEqual(rooms["text"], "mine")

    def test_gitignore(self):
        """A project in a repository keeps what is ignored there."""
        project = self.folder / "My Project"
        project.mkdir()

        for before, after in (("*.o", "*.o\n.sk4/\n"),
                              ("a\n/.sk4/\r\n", "a\n/.sk4/\r\n")):
            (project / ".gitignore").write_bytes(before.encode())
            self.create()
            self.assertEqual((project / ".gitignore").read_bytes(),
                             after.encode())
            shutil.rmtree(project)
            project.mkdir()

    def test_unicode_path(self):
        """A path may have characters that the engine doesn't know."""
        folder = self.folder / "\u0457\u0436\u0430\u043a"
        error = self.error(CALLED_WRONG, "project", "create", folder)
        self.assertEqual(error["code"], "invalid-parameter")

        project = self.result("project", "create", folder, "--name", "Hedgehog")
        self.assertEqual(project["path"], str(folder))

        (folder / "hedgehog/a.txt").write_text("a")
        found = self.result("file", "read", "a.txt", cwd=folder)
        self.assertEqual(found["source"]["path"], str(folder / "hedgehog/a.txt"))

    def run_game(self, *arguments, map=None, code=DONE):
        options = ["--headless", "--timeout", "50"]
        if map is not None:
            options += ["--map", map]
        return self.answer("project", "run", *options, "--", *arguments,
                           cwd=self.project, code=code)

    def test_run(self):
        self.project = self.create("--startMap", "rooms")

        # the exit code of the game is 0 for all of these
        error = self.run_game("+quit", code=FAILED)["error"]
        self.assertEqual(
            (error["code"], error["message"], error["details"]),
            ("game-failed", "couldn't load maps/rooms", {"exitCode": 0}))
        error = self.run_game("+quit", map="nix", code=FAILED)["error"]
        self.assertEqual(error["message"], "Can't find map maps/nix.map")

        # what the game writes is content of the project
        self.run_game("+dmap", "rooms", "+quit", map="")
        self.assertTrue((self.project / "my_project/maps/rooms.proc").exists())

        answer = self.run_game("+wait", "5", "+quit")
        self.assertEqual(answer["result"], {"exitCode": 0})
        warnings = [warning["message"] for warning in answer["warnings"]]
        self.assertIn("Couldn't load gui: 'guis/mainmenu.gui'", warnings)

        # the folder of the project has capital letters, its content doesn't
        self.assertEqual(
            [text for text in warnings if "Non-portable" in text], [])

        # saves and configuration are its own, and the user has no more now
        save = self.project / ".sk4/save/my_project"
        self.assertTrue((save / "config.spec").exists())
        self.assertFalse((self.folder / "home").exists())

    def test_timeout(self):
        self.project = self.create()
        error = self.error(FAILED, "project", "run", "--headless", "--timeout",
                           "0.5", cwd=self.project)
        self.assertEqual(error["code"], "timeout")

    # ------------------------------------------------------------ changes

    def test_write(self):
        project = self.create()
        text = "// caf\xe9\nvoid main() {\n}\n"
        write = ["file", "write", "script/Mine.script", text]
        file = project / "my_project/script/mine.script"

        dry = self.result(*write, "--dry-run", cwd=project)
        self.assertTrue(dry["dryRun"])
        self.assertIn("+// caf\xe9\n", dry["files"][0]["diff"])
        self.assertFalse(file.exists())

        written, = self.result(*write, cwd=project)["files"]
        self.assertEqual(written, {"path": "script/mine.script",
                                   "file": str(file), "new": True})
        self.assertEqual(file.read_bytes(), text.encode("latin-1"))

        for code, path in (("no-project", "a.txt"),
                           ("invalid-parameter", "../a.txt"),
                           ("invalid-file", "packed/image.bin")):
            exit = CALLED_WRONG if code == "invalid-parameter" else FAILED
            options = {} if code == "no-project" else {"cwd": project}
            error = self.error(exit, "file", "write", path, "x", **options)
            self.assertEqual(error["code"], code)
        self.assertFalse((self.data / "base/a.txt").exists())

        # a map has to stay one
        error = self.error(FAILED, "file", "write", "maps/new.map",
                           "Version 2\n{\n\"classname\"\n}\n", cwd=project)
        self.assertEqual((error["code"], error["file"], error["line"]),
                         ("invalid-file", "maps/new.map", 4))

    def test_write_over_game(self):
        """A file of the game stays, the project gets one over it."""
        project = self.create()
        before = (self.data / "base/maps/rooms.map").read_bytes()
        after = before.replace(b"classname", b"CLASSNAME", 1) + b"// end\n"

        run = self.start("file", "write", "maps/rooms.map",
                         after.decode("latin-1"), "--dry-run", "--output",
                         "text", cwd=project)
        self.assertEqual((run.returncode, run.stderr), (DONE, ""))

        # the diff is one that other tools understand
        (self.folder / "maps").mkdir()
        (self.folder / "maps/rooms.map").write_bytes(before)
        subprocess.run(["patch", "-p1", "--fuzz=0"], input=run.stdout,
                       encoding="latin-1", cwd=self.folder, check=True,
                       stdout=subprocess.DEVNULL)
        self.assertEqual((self.folder / "maps/rooms.map").read_bytes(), after)

        self.result("file", "write", "maps/rooms.map", after.decode("latin-1"),
                    cwd=project)
        self.assertEqual((project / "my_project/maps/rooms.map").read_bytes(),
                         after)
        self.assertEqual((self.data / "base/maps/rooms.map").read_bytes(),
                         before)

    def test_batch_saving(self):
        project = self.create()
        first, second = (project / "my_project" / name for name in "ab")

        def batch(*options, fails=False, code=DONE):
            lines = [{"operation": "file.write",
                      "parameters": {"path": name, "text": name}}
                     for name in ("a", "b")]
            lines.append({"operation": "file.read",
                          "parameters": {"path": "nix" if fails else "a"}})
            run = self.start("batch", *options, cwd=project,
                             text="\n".join(map(json.dumps, lines)))
            self.assertEqual(run.returncode, code)
            return [json.loads(line) for line in run.stdout.splitlines()]

        # what is not written yet can be read
        answers = batch("--dry-run")
        self.assertEqual(answers[-1]["result"]["text"], "a")
        self.assertEqual(len(answers), 3)
        self.assertFalse(first.exists())

        answers = batch("--atomic", fails=True, code=FAILED)
        self.assertEqual(answers[-1]["error"]["code"], "batch-failed")
        self.assertFalse(first.exists())

        answers = batch("--atomic")
        self.assertEqual([file["path"] for file in answers[-1]["result"]["files"]],
                         ["a", "b"])
        self.assertTrue(first.exists() and second.exists())

        first.unlink()
        batch(fails=True, code=FAILED)
        self.assertTrue(first.exists())

    # ------------------------------------------------------------ the engine

    def test_engine_broke(self):
        data = self.folder / "empty"
        (data / "base").mkdir(parents=True)

        error = self.error(ENGINE_BROKE, "file", "list", "--data", data,
                           data=False)
        self.assertEqual(error["code"], "engine-broken")
        self.assertIn("default.cfg", error["message"])

        # the rest of a batch has no engine
        line = '{"operation": "file.list"}\n'
        run = self.start("batch", "--data", data, text=line * 2, data=False)
        self.assertEqual(run.returncode, ENGINE_BROKE)
        self.assertEqual(run.stdout.count("\n"), 1)

    def test_crash(self):
        """A signal that kills it still leaves an answer."""
        with subprocess.Popen(
                [SK4, "batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                stderr=subprocess.PIPE, env=self.environment) as process:
            process.stdin.write(b'{"operation": "engine.info"}\n')
            process.stdin.flush()
            self.assertTrue(json.loads(process.stdout.readline())["ok"])

            process.send_signal(signal.SIGABRT)
            answer = json.loads(process.stdout.read())
            self.assertIn(b"signal caught", process.stderr.read())

        self.assertEqual(answer["error"]["code"], "engine-broken")
        self.assertEqual(process.returncode, ENGINE_BROKE)


if __name__ == "__main__":
    unittest.main()
