#!/usr/bin/env python3
"""Run the demo maps for a fixed number of tics and compare the simulation.

    game_state.py run OUT                  play everything, dump into OUT
    game_state.py run OUT --against REF    ... and compare with REF
    game_state.py diff A B                 compare two runs

REF is the OUT of an earlier run, of the code before your change. A dump has
the entities with their physics, health, animations and script variables, to
the last bit: a refactor of game code must not change any of it. The dumps
come from game data: keep them out of git.
"""

import argparse
import hashlib
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from itertools import zip_longest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIMEOUT = 600

# What happens in each run. Every "dump" writes the state at that moment,
# the player stands still but for `setviewpos`.
RUNS = {
    # the intro: scripted characters, movers, cameras
    "city1": ["map game/demo_mars_city1", *["wait 600", "dump"] * 4],

    # an imp and zombies at the start of the map, one after another
    "city2": [
        "map game/demo_mars_city2", "wait 300", "dump",
        "god", "give all", "spawn monster_demon_imp", "wait 300", "dump",
        "spawn moveable_barrel1", "wait 60",
        "spawn monster_zombie_maint", "wait 300", "dump",
        "killMonsters", "wait 300", "dump",
    ],

    # machinery, and a fight between whoever is around
    "underground": [
        "map game/demo_mc_underground", "wait 300", "dump",
        "god", "setviewpos 528 -832 80 290", "wait 60",
        "spawn monster_demon_imp", "spawn monster_zombie_fat",
        "wait 300", "dump",
        "setviewpos 1552 -1552 80 110", "wait 60",
        "spawn moveable_barrel1", "spawn monster_demon_imp",
        "wait 300", "dump",
        "kill", "wait 300", "dump",
    ],
}


# ---------------------------------------------------------------- run


def script(steps):
    """The console commands of a run, with numbers for its dumps."""
    lines = []
    dumps = 0

    for step in steps:
        if step == "dump":
            dumps += 1
            step = f'dumpGameState "state-{dumps}.txt"'
        lines.append(step)

    return "\n".join([*lines, "quit", ""])


def play(name, args):
    """Do a run in its own process, return what went wrong."""
    log = args.out / f"{name}.log"

    with tempfile.TemporaryDirectory(prefix="game-state-") as save:
        # base/ or demo/, the engine picks by the data it finds
        for game in "base", "demo":
            (Path(save) / game).mkdir()
            (Path(save) / game / "state.cfg").write_text(script(RUNS[name]))

        settings = {"com_fixedStep": 1, "in_tty": 0}

        # node.mjs mounts the folders where the web build looks for them
        if args.binary.suffix == ".mjs":
            command = [
                "node", ROOT / "web/node.mjs", args.binary, args.data, save]
        else:
            command = [args.binary]
            settings |= {"fs_basepath": args.data, "fs_savepath": save}

        for key, value in settings.items():
            command += ["+set", key, str(value)]
        command += ["+exec", "state.cfg"]

        with log.open("wb") as output:
            try:
                code = subprocess.run(
                    command, stdin=subprocess.DEVNULL, stdout=output,
                    stderr=output, timeout=TIMEOUT).returncode
            except subprocess.TimeoutExpired:
                code = f"none after {TIMEOUT} s"

        for dump in Path(save).glob("*/state-*.txt"):
            (args.out / f"{name}-{dump.name}").write_bytes(dump.read_bytes())

    problems = [] if code == 0 else [f"{name}: exit code {code}, see {log}"]
    found = len(list(args.out.glob(f"{name}-state-*.txt")))
    if found != (wanted := RUNS[name].count("dump")):
        problems.append(f"{name}: {found} dumps of {wanted}, see {log}")

    return problems


def run(args):
    names = args.only or list(RUNS)
    if unknown := set(names) - set(RUNS):
        sys.exit(f"no run {', '.join(unknown)}, there are {', '.join(RUNS)}")

    # dumps of an earlier run must not pass for new ones
    args.out.mkdir(parents=True, exist_ok=True)
    for name in names:
        for old in args.out.glob(f"{name}-state-*.txt"):
            old.unlink()

    start = time.monotonic()
    with ThreadPoolExecutor(args.jobs) as pool:
        results = pool.map(lambda name: play(name, args), names)
        problems = [problem for result in results for problem in result]

    dumps = [path for name in names
        for path in sorted(args.out.glob(f"{name}-state-*.txt"))]
    for path in dumps:
        print(hashlib.sha256(path.read_bytes()).hexdigest()[:16], path.name)

    print(f"{len(dumps)} dumps in {time.monotonic() - start:.0f} s, "
        f"in {args.out}")
    print(*problems, sep="\n", end="\n" if problems else "")

    if args.against:
        same = compare(args.against, args.out, [path.name for path in dumps])
        return same and not problems

    return not problems


# --------------------------------------------------------------- diff


def compare(a, b, names):
    """Compare the named dumps of two runs, return if they match."""
    failed = 0

    for name in names:
        if missing := [str(d) for d in (a, b) if not (d / name).exists()]:
            print(f"FAIL {name}: not in {' and '.join(missing)}")
            failed += 1
            continue

        left, right = ((d / name).read_text().split("\n") for d in (a, b))
        if left == right:
            continue

        # the first line that differs, and the entity it belongs to
        failed += 1
        heading = ""
        for old, new in zip_longest(left, right, fillvalue="<end>"):
            if old != new:
                print(f"FAIL {name}: {heading}\n  - {old.strip()}"
                    f"\n  + {new.strip()}")
                break
            if not old.startswith("\t"):
                heading = old

    print(f"{len(names) - failed} of {len(names)} match")
    return failed == 0


def diff(args):
    names = {path.name for d in (args.a, args.b)
        for path in d.glob("*-state-*.txt")}
    if not names:
        sys.exit("no dumps")
    return compare(args.a, args.b, sorted(names))


# --------------------------------------------------------------- main


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)

    command = commands.add_parser("run",
        help="play the maps, compare them with an earlier run")
    command.add_argument("out", type=Path)
    command.add_argument("--against", type=Path, metavar="REF")
    command.add_argument("--binary", type=Path,
        default=ROOT / "build/linux-release/sktech4-headless",
        help="or sktech4-headless.mjs of a web build")
    command.add_argument("--data", type=Path,
        default=Path("~/assets/doom3-demo").expanduser(),
        help="fs_basepath, the Doom 3 demo (%(default)s)")
    command.add_argument("--only", nargs="+", metavar="RUN")
    command.add_argument("--jobs", type=int, default=3)
    command.set_defaults(action=run)

    command = commands.add_parser("diff", help="compare two runs")
    command.add_argument("a", type=Path)
    command.add_argument("b", type=Path)
    command.set_defaults(action=diff)

    args = parser.parse_args()
    sys.exit(0 if args.action(args) else 1)


if __name__ == "__main__":
    main()
