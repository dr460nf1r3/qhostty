#!/bin/bash
# input-method.sh MODE ENGINE TEXT [SCALE]: types TEXT with an input method and
# commits it with the space key. Prints the bytes that reach the terminal.
#
#   input-method.sh kwin pinyin nihao       fcitx5 through KWin
#   input-method.sh plugin mozc nihongo 2   fcitx5 through its Qt plugin
#   input-method.sh ibus libpinyin nihao    ibus through its Qt plugin
directory=$(dirname "$0")
# shellcheck source=qt/dev/sessions/session.sh
source "$directory/session.sh"

mode=$1 engine=$2 text=$3
options=()
SESSION_FCITX_PROFILE="[Groups/0]
Name=Default
Default Layout=us
DefaultIM=$engine

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=$engine
Layout=

[GroupOrder]
0=Default"
case $mode in
  kwin)
    setup=
    options=(--inputmethod /usr/bin/fcitx5)
    ;;
  plugin)
    setup="export QT_IM_MODULE=fcitx
fcitx5 -d --disable wayland,xim
sleep 3"
    ;;
  ibus)
    setup="export QT_IM_MODULE=ibus GSETTINGS_BACKEND=memory
ibus-daemon -d -r --panel=disable
sleep 3
ibus engine xkb:us::eng"
    ;;
  *)
    echo "Unknown mode: $mode" >&2
    exit 2
    ;;
esac

session_start "input-$mode-$engine" "${4:-1}" "$setup" "${options[@]}"
session_command "python3 $directory/input.py $out/input"
if [ "$mode" = ibus ]; then
  ibus engine "$engine"
else
  fcitx5-remote -s "$engine"
fi
sleep 1
xdotool type --delay 120 "$text"
sleep 2
session_screenshot preedit
xdotool key space
sleep 1
xdotool key Return
sleep 1
session_screenshot commit
session_stop
cat "$out/input"
