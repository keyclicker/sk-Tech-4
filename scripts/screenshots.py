#!/usr/bin/env python3
"""Draw a fixed list of views with sktech4 and compare the pictures.

    screenshots.py run OUT                  draw everything into OUT
    screenshots.py run OUT --against REF    ... and compare with REF
    screenshots.py diff A B                 compare two runs

REF is the OUT of an earlier run. The pictures are made from game data:
keep them out of git. Views are in tests/screenshots/views.toml.
Needs Python 3.11, numpy and Pillow.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
import tomllib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
VIEWS = ROOT / "tests/screenshots/views.toml"

# the harness itself needs these, whatever the views ask for
FIXED = {"com_fixedStep": 1, "r_fullscreen": 0, "in_tty": 0}

DEFAULT_WAIT = 30
TIMEOUT = 300


# ---------------------------------------------------------------- run


def script(session):
    """The console commands of a session."""
    lines = []

    if "map" in session:
        lines.append(f"map {session['map']}")
    lines += session.get("setup", [])

    for view in session["views"]:
        if "at" in view:
            lines.append(f"setviewpos {view['at']}")
        lines += view.get("do", [])
        lines.append(f"wait {view.get('wait', DEFAULT_WAIT)}")
        lines.append(f"screenshot \"{view['name']}.png\"")

    return "\n".join([*lines, "quit", ""])


def draw(name, session, settings, args):
    """Run a session in its own process, return what went wrong."""
    log = args.out / f"{name}.log"

    with tempfile.TemporaryDirectory(prefix="screenshots-") as save:
        # base/ or demo/, the engine picks by the data it finds
        for game in "base", "demo":
            folder = Path(save) / game
            if files := session.get("files"):
                shutil.copytree(VIEWS.parent / files, folder)
            else:
                folder.mkdir()
            (folder / "views.cfg").write_text(script(session))

        settings = settings | {"fs_basepath": args.data, "fs_savepath": save}
        command = [args.binary]
        for key, value in settings.items():
            command += ["+set", key, str(value)]
        command += ["+exec", "views.cfg"]

        # no window and no sound, even on a desktop
        env = os.environ | {
            "SDL_VIDEO_DRIVER": args.video_driver,
            "SDL_AUDIO_DRIVER": "dummy",
        }

        with log.open("wb") as output:
            try:
                code = subprocess.run(
                    command, env=env, stdin=subprocess.DEVNULL,
                    stdout=output, stderr=output, timeout=TIMEOUT,
                ).returncode
            except subprocess.TimeoutExpired:
                code = f"none after {TIMEOUT} s"

        for picture in Path(save).glob("*/*.png"):
            target = args.out / f"{name}-{picture.name}"
            target.write_bytes(picture.read_bytes())

    problems = [] if code == 0 else [f"{name}: exit code {code}, see {log}"]

    # release builds go on after an error of the API, a test must not
    errors = b"WebGPU, 1 of", b"WebGPU can't use an object"
    if any(error in log.read_bytes() for error in errors):
        problems.append(f"{name}: WebGPU errors, see {log}")

    for view in session["views"]:
        if not (args.out / f"{name}-{view['name']}.png").exists():
            problems.append(f"{name}-{view['name']}: no picture, see {log}")

    return problems


def run(args):
    views = tomllib.loads(VIEWS.read_text())
    sessions = views["session"]

    if args.only:
        if unknown := set(args.only) - set(sessions):
            sys.exit(f"no session {', '.join(unknown)} in {VIEWS}")
        sessions = {name: sessions[name] for name in args.only}

    settings = views["settings"] | FIXED
    if args.backend:
        settings["r_backend"] = args.backend
    settings |= dict(item.split("=", 1) for item in args.set)

    # pictures of an earlier run must not pass for new ones
    args.out.mkdir(parents=True, exist_ok=True)
    for name in sessions:
        for old in args.out.glob(f"{name}-*.png"):
            old.unlink()

    start = time.monotonic()
    with ThreadPoolExecutor(args.jobs) as pool:
        results = pool.map(
            lambda item: draw(*item, settings, args), sessions.items())
        problems = [problem for result in results for problem in result]

    count = sum(len(session["views"]) for session in sessions.values())
    print(f"{count} views in {time.monotonic() - start:.0f} s, in {args.out}")
    print(*problems, sep="\n", end="\n" if problems else "")

    if args.against:
        names = [f"{name}-{view['name']}.png"
            for name, session in sessions.items() for view in session["views"]]
        same = compare(args.against, args.out, names, args)
        return same and not problems

    return not problems


# --------------------------------------------------------------- diff


def load(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(np.int16)


def allowances():
    """How many percent of a picture two backends may draw differently."""
    sessions = tomllib.loads(VIEWS.read_text())["session"]

    return {f"{name}-{view['name']}.png": view["percent"]
        for name, session in sessions.items()
        for view in session["views"] if "percent" in view}


def compare(a, b, names, args):
    """Compare the named pictures of two runs, return if they match."""
    out = args.diff or b / "diff"
    allowed = allowances() if args.max_percent else {}
    failed = 0

    for name in names:
        # a picture of an earlier comparison must not stay
        (out / name).unlink(missing_ok=True)

        if missing := [str(d) for d in (a, b) if not (d / name).exists()]:
            print(f"FAIL {name}: not in {' and '.join(missing)}")
            failed += 1
            continue

        left, right = load(a / name), load(b / name)
        if left.shape != right.shape:
            print(f"FAIL {name}: the sizes differ")
            failed += 1
            continue

        delta = np.abs(left - right).max(axis=2)
        percent = 100 * np.mean(delta > args.max_delta)
        if not delta.any():
            continue

        good = percent <= max(args.max_percent, allowed.get(name, 0))
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {name}: max delta {delta.max()}, "
            f"{percent:.3f}% of pixels over {args.max_delta}, "
            f"mean {np.abs(left - right).mean():.3f}")

        # both pictures and the difference, bright enough to see
        glow = np.repeat(np.where(delta > 0, 55 + delta * 8, 0)[..., None], 3, 2)
        strip = np.concatenate([left, right, glow.clip(0, 255)], axis=1)
        out.mkdir(parents=True, exist_ok=True)
        Image.fromarray(strip.astype(np.uint8)).save(out / name)

    print(f"{len(names) - failed} of {len(names)} match"
        + (f", differences in {out}" if out.exists() else ""))
    return failed == 0


def diff(args):
    names = {path.name for d in (args.a, args.b) for path in d.glob("*.png")}
    if not names:
        sys.exit("no pictures")
    return compare(args.a, args.b, sorted(names), args)


# --------------------------------------------------------------- main


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)

    tolerance = argparse.ArgumentParser(add_help=False)
    tolerance.add_argument("--max-delta", type=int, default=0,
        help="a channel may differ by this much, of 255 (0)")
    tolerance.add_argument("--max-percent", type=float, default=0,
        help="this many pixels may differ by more (0)")
    tolerance.add_argument("--diff", type=Path,
        help="where to put pictures of the differences (the second run)")

    command = commands.add_parser("run", parents=[tolerance],
        help="draw the views, compare them with an earlier run")
    command.add_argument("out", type=Path)
    command.add_argument("--against", type=Path, metavar="REF")
    command.add_argument("--binary", type=Path,
        default=ROOT / "build/linux-release/sktech4")
    command.add_argument("--data", type=Path,
        default=Path("~/assets/doom3-demo").expanduser(),
        help="fs_basepath, the Doom 3 demo (%(default)s)")
    command.add_argument("--backend", help="value for r_backend")
    command.add_argument("--set", action="append", default=[],
        metavar="CVAR=VALUE", help="one more setting, wins over the others")
    command.add_argument("--only", nargs="+", metavar="SESSION")
    command.add_argument("--jobs", type=int, default=4)
    command.add_argument("--video-driver", default="offscreen",
        help="SDL's video driver (%(default)s)")
    command.set_defaults(action=run)

    command = commands.add_parser("diff", parents=[tolerance],
        help="compare two runs")
    command.add_argument("a", type=Path)
    command.add_argument("b", type=Path)
    command.set_defaults(action=diff)

    args = parser.parse_args()
    sys.exit(0 if args.action(args) else 1)


if __name__ == "__main__":
    main()
