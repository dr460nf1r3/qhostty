#!/bin/bash
# scale.sh SCALE: checks a screen scale such as 1.25 or 2. Prints the position
# of each click in pixels, the size of the grid and the cell of each click.
directory=$(dirname "$0")
# shellcheck source=qt/dev/sessions/session.sh
source "$directory/session.sh"

SESSION_CONFIG='keybind = f8=toggle_tab_overview
keybind = f9=toggle_quick_terminal'
session_start "scale-$1" "$1" ''
session_command "python3 $directory/cells.py $out/cells"
session_screenshot cells
for position in '100 200' '601 401' '1100 700'; do
  # shellcheck disable=SC2086
  xdotool mousemove $position click 1
  echo "click at $position"
  sleep 0.5
done
xdotool key q
sleep 0.5
xdotool key ctrl+shift+o
sleep 2
session_command 'echo right'
xdotool key ctrl+shift+t
sleep 2
session_command 'echo second'
session_screenshot tabs
xdotool key F8
sleep 2
session_screenshot overview
xdotool key Escape
sleep 1
xdotool key F9
sleep 3
session_command 'echo quick'
session_screenshot quick-terminal
session_stop
cat "$out/cells"
