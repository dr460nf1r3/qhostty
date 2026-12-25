#!/usr/bin/env python3
"""Print a CI warning if a new Ghostty needs a change in the settings window.

Usage: check-settings.py config-schema.json

It never fails, because the daily rebase must not stop for this.
"""
import json
import pathlib
import re
import sys

# Documentation of options that do nothing in Qhostty, or that describe
# another Ghostty app.
FOREIGN = re.compile(
    r"only (currently )?(supported|implemented|available)( currently)? "
    r"(on|in|with) (the )?(macOS(?! and)|GTK|Linux \(GTK)"
    r"|only (affects|applies to) GTK|\bGTK (Wayland )?only"
    r"|CLI-only|can't currently be set"
)


def warn(text):
    print(f"::warning::{text}")


def main():
    settings = pathlib.Path(__file__).resolve().parent.parent / "settings"
    options = {o["key"]: o for o in json.load(open(sys.argv[1]))["options"]}
    hints = json.loads((settings / "hints.json").read_text())
    types = (settings / "text-types.txt").read_text().splitlines()
    known = {line.strip() for line in types if not line.startswith("#")}

    for key, option in options.items():
        if option["kind"] == "text" and option["type"] not in known:
            warn(f"Config option {key} has the new type {option['type']}. "
                 "The settings window shows it as text.")

    for name in hints["hidden"] + hints["shown"]:
        if not name.endswith("-") and name not in options:
            warn(f"hints.json: Ghostty no longer has the option {name}.")
    for category in hints["categories"]:
        for group in category["groups"]:
            for name in set(group["options"]) - set(options):
                warn(f"hints.json: Ghostty no longer has the option {name}.")
    for key, values in hints["hiddenValues"].items():
        for value in set(values) - set(options.get(key, {}).get("values", [])):
            warn(f"hints.json: {key} no longer has the value {value}.")

    def hidden(key):
        return key not in hints["shown"] and any(
            key.startswith(name) if name.endswith("-") else key == name
            for name in hints["hidden"])

    for key, option in options.items():
        docs = " ".join(option["docs"].split())
        for old, new in hints["corrections"].get(key, []):
            if old not in docs:
                warn(f"hints.json: the documentation of {key} changed. "
                     f"Not found: {old}")
            docs = docs.replace(old, new)
        if not hidden(key) and FOREIGN.search(docs):
            warn(f"The option {key} may have no effect in Qhostty. Test it, "
                 "then hide it or correct its documentation in hints.json.")


if __name__ == "__main__":
    main()
