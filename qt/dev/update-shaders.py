#!/usr/bin/env python3
"""Writes settings/shaders.json, the list of shaders in the settings window.

Usage: update-shaders.py CLONE

CLONE is a clone of https://github.com/hackrdotsh/ghostty-shaders. The list
names the commit of the clone and the checksum of each shader. The shaders are
not part of Qhostty, because many of them have no license or a non-commercial
one. Qhostty downloads a shader when the user chooses it.
"""

import hashlib
import json
import pathlib
import subprocess
import sys

REPOSITORY = "hackrdotsh/ghostty-shaders"
# Shaders that do not work in Ghostty.
BROKEN = []


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    clone = pathlib.Path(sys.argv[1])
    commit = subprocess.run(
        ["git", "-C", clone, "rev-parse", "HEAD"],
        check=True, capture_output=True, text=True).stdout.strip()
    shaders = []
    for path in sorted(clone.iterdir(), key=lambda path: path.name.lower()):
        # Some shaders have no file extension.
        if not path.is_file() or path.suffix not in ("", ".glsl"):
            continue
        content = path.read_bytes()
        if b"mainImage" not in content or path.stem in BROKEN:
            continue
        shaders.append({
            "name": path.stem,
            "file": path.name,
            "sha256": hashlib.sha256(content).hexdigest(),
        })
    lines = ",\n".join("    " + json.dumps(shader) for shader in shaders)
    target = pathlib.Path(__file__).parent.parent / "settings/shaders.json"
    target.write_text(
        "{\n"
        f'  "repository": "https://github.com/{REPOSITORY}",\n'
        '  "source": "https://raw.githubusercontent.com/'
        f'{REPOSITORY}/{commit}/",\n'
        f'  "shaders": [\n{lines}\n  ]\n'
        "}\n")


if __name__ == "__main__":
    main()
