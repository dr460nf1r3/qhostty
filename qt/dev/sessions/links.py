"""Prints paths. Writes the position of each path in the terminal in pixels."""

import os
import re
import socket
import sys
import termios
import tty

# Asks for the size of a cell.
settings = termios.tcgetattr(0)
tty.setraw(0)
os.write(1, b"\x1b[16t")
answer = b""
while not answer.endswith(b"t"):
    answer += os.read(0, 1)
termios.tcsetattr(0, termios.TCSANOW, settings)
cell_height, cell_width = map(int, re.findall(rb"\d+", answer)[1:])

folder = os.path.expanduser("~/Pictures/Screenshots")
url = f"file://{socket.gethostname()}{folder}/one.png"
lines = [
    f"{folder}/one.png",
    "~/Pictures/Screenshots/one.png",
    "Pictures/Screenshots/one.png",
    "notes.txt",
    f"{folder}/my picture.png",
    f"{folder}/Screenshot 2026-12-24 at 10.00.png",
    f"'{folder}/photo (1).png'",
    f"{folder}/a#b.png",
    f"{folder}/Grün.png",
    "Pictures/Screenshots/my\\ picture.png",
    f"\x1b]8;;{url}\x1b\\one.png\x1b]8;;\x1b\\",
    f"\x1b]8;;file://{folder}/my%20picture.png\x1b\\my picture.png\x1b]8;;\x1b\\",
    f"Read({folder}/one.png)",
    f"{folder}",
]
with open(sys.argv[1], "w") as log:
    os.write(1, b"\x1b[2J\x1b[H")
    for index, line in enumerate(lines):
        row = 2 * index + 1
        os.write(1, f"\x1b[{row + 1};1H{line}".encode())
        # The pointer is over the last part of a path, where it has one.
        text = line.split("\x1b\\")[1] if "\x1b" in line else line
        text = text.replace("\x1b]8;;", "")
        cell = len(text) - 4
        print(
            int((row + 0.5) * cell_height),
            int((cell + 0.5) * cell_width),
            line.replace("\x1b", ""),
            sep="\t",
            file=log,
        )
input()
