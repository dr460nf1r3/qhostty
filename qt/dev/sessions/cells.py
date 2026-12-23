"""Shows a ruler and writes the grid size and the cell of each click."""

import fcntl
import os
import re
import struct
import sys
import termios
import tty

rows, columns, width, height = struct.unpack(
    "HHHH", fcntl.ioctl(0, termios.TIOCGWINSZ, bytes(8))
)
settings = termios.tcgetattr(0)
with open(sys.argv[1], "w", buffering=1) as log:
    log.write(f"grid {columns}x{rows}, {width}x{height} pixels\n")
    tty.setraw(0)
    ruler = "".join("|" if x % 10 == 0 else "." for x in range(3, columns + 1))
    lines = "".join(f"\x1b[{y};1H{y:02}{ruler}" for y in range(1, rows + 1))
    # Mouse reports with SGR coordinates.
    os.write(1, ("\x1b[?1000h\x1b[?1006h" + lines).encode())
    data = b""
    while not data.endswith(b"q"):
        data += os.read(0, 1024)
    log.writelines(
        f"click in column {int(column)}, row {int(row)}\n"
        for column, row in re.findall(rb"\x1b\[<0;(\d+);(\d+)M", data)
    )
    os.write(1, b"\x1b[?1000l\x1b[?1006l\x1b[2J\x1b[H")
termios.tcsetattr(0, termios.TCSANOW, settings)
