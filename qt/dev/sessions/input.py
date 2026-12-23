"""Writes the bytes that arrive, with bracketed paste on. Ends with Ctrl+D."""

import os
import sys
import termios
import tty

settings = termios.tcgetattr(0)
with open(sys.argv[1], "w", buffering=1) as log:
    tty.setraw(0)
    # Away from the prompt, so that a wrong candidate window position shows.
    os.write(1, b"\x1b[?2004h\x1b[2J\x1b[4;12H> ")
    data = b""
    while b"\x04" not in data:
        data = os.read(0, 1024)
        log.write(f"{data!r} {data.decode(errors='replace')!r}\n")
        os.write(1, data.replace(b"\x1b[200~", b"").replace(b"\x1b[201~", b""))
    os.write(1, b"\x1b[?2004l")
termios.tcsetattr(0, termios.TCSANOW, settings)
