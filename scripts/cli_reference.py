#!/usr/bin/env python3
"""Write docs/cli-reference.md from what `sk4 describe` says.

    scripts/cli_reference.py [--check] [--binary build/linux-release/sk4]
"""

import argparse
import json
import subprocess
import sys
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / "docs/cli-reference.md"

INTRO = """\
# Reference of sk4

Made by `scripts/cli_reference.py` from the table of operations, don't edit it
by hand. What an operation is, and how input and output work, is in
[cli.md](cli.md).
"""


def wrap(text, indent=""):
    """Lines of 80 columns, all but the first behind an indent."""
    return textwrap.fill(text, 80, subsequent_indent=indent,
                         break_long_words=False, break_on_hyphens=False)


def type_name(schema):
    if "enum" in schema:
        return " or ".join(f"`{value}`" for value in schema["enum"])
    if isinstance(schema["type"], list):
        return " or ".join(schema["type"])
    if schema["type"] == "array":
        if schema.get("maxItems") == 3:
            return "vector"
        return "list of " + type_name(schema["items"])
    if schema["type"] == "object":
        return "`key=value`"
    return schema.get("format", schema["type"])


def parameter(name, schema, operation):
    notes = [type_name(schema)]
    if name in operation["parameters"]["required"]:
        notes.append("required")
    if "default" in schema:
        notes.append(f"default `{json.dumps(schema['default'])}`")

    positional = name in operation["positional"]
    label = f"`{name}`" if positional else f"`--{name}`"
    text = f"- {label} ({', '.join(notes)}): {schema['description']}"
    return wrap(text, "  ")


def section(operation):
    properties = operation["parameters"]["properties"]
    needs = operation["needs"]
    facts = [f"Needs the {needs} of the engine."] if needs != "nothing" else []
    if operation["changes"]:
        facts.append("Changes files.")

    lines = [f"## `{operation['name']}`", "",
             wrap(" ".join([operation["help"], *facts])), ""]
    if properties:
        lines += [parameter(name, schema, operation)
                  for name, schema in properties.items()]
        lines.append("")
    return "\n".join(lines)


def page(table):
    errors = ["## Error codes", "", "| Code | Exit code | Meaning |",
              "| --- | --- | --- |"]
    exit_codes = {"failed": 1, "called wrong": 2, "engine broke": 3}

    for error in table["errors"]:
        errors.append(f"| `{error['code']}` | {exit_codes[error['kind']]} "
                      f"| {error['help']} |")

    sections = [section(operation) for operation in table["operations"]]
    return "\n".join([INTRO, *sections, "\n".join(errors), ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="change nothing")
    parser.add_argument("--binary", type=Path,
                        default=ROOT / "build/linux-release/sk4")
    args = parser.parse_args()

    answer = json.loads(subprocess.check_output([args.binary, "describe"]))
    text = page(answer["result"])

    if not args.check:
        PAGE.write_text(text)
    elif not PAGE.exists() or PAGE.read_text() != text:
        sys.exit("docs/cli-reference.md is old, run scripts/cli_reference.py")


if __name__ == "__main__":
    main()
