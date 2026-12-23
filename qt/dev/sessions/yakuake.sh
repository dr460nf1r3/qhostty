#!/bin/bash
# Uses the terminal part of Qhostty in Yakuake.
#
#   yakuake.sh [OPACITY]
. "$(dirname "$0")/session.sh"

opacity=${1:-0.7}
failed=0

check() {
  if [ "$2" = "$3" ]; then
    echo "ok: $1"
  else
    echo "FAILED: $1: \"$2\" instead of \"$3\""
    failed=1
  fi
}

call() {
  local path=$1 method=$2
  shift 2
  dbus-send --session --print-reply=literal --dest=org.kde.yakuake \
    "/yakuake/$path" "org.kde.yakuake.$method" "$@" | sed 's/^ *//'
}

run_file() {
  session_command "$1 > \$HOME/result"
  cat "$HOME/result"
}

# The first row with the color of the panel.
panel_top() {
  import -window root -crop 1x800+600+0 -depth 8 txt:- |
    awk -F'[,:]' '!/^#/ && !/#000000/ { print $2; exit }'
}

yakuake_ready() {
  for _ in {1..40}; do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / \
      org.freedesktop.DBus.NameHasOwner string:org.kde.yakuake 2> /dev/null |
      grep -q true && break
    sleep 0.5
  done
  sleep 1
  call window toggleWindowState
}
export -f call yakuake_ready

SESSION_PROGRAM=yakuake
SESSION_CONFIG="maximize = false
background = 203040
background-opacity = $opacity
background-blur = true"
session_start "yakuake-$opacity" 1 '
  printf "[Dialogs]\nFirstRun=false\n[Window]\nShowPopup=false\nHeight=60\nDynamicTabTitles=true\n" \
    > "$XDG_CONFIG_HOME/yakuakerc"
  yakuake_ready &'

session_screenshot first
check "position when it opens" "$(panel_top)" 0
check "part" "$(grep -oE '[^/]*part\.so' "/proc/$(pgrep -nx yakuake)/maps" |
  sort -u)" qhosttypart.so

session_command 'cd /usr/share; echo -ne "\e]2;my title\a"; sleep 3'
session_screenshot title
check "title" "$(call tabs tabTitle int32:0)" "my title"

call sessions setTerminalMonitorActivityEnabled int32:0 boolean:true
call sessions setTerminalMonitorSilenceEnabled int32:0 boolean:true
call sessions splitTerminalLeftRight int32:0 > /dev/null
sleep 2
check "folder of a new split" "$(run_file pwd)" /usr/share
split_tty=$(run_file tty)
call sessions addSession > /dev/null
sleep 2
check "folder of a new tab" "$(run_file pwd)" /usr/share
tab_tty=$(run_file tty)
session_screenshot tab
check "terminals differ" "$([ "$split_tty" != "$tab_tty" ] && echo yes)" yes

session_command exit
check "tabs after exit" "$(call sessions sessionIdList)" 0
check "focus after exit" "$(run_file tty)" "$split_tty"

call window toggleWindowState
sleep 1
call window toggleWindowState
sleep 2
check "position when it opens again" "$(panel_top)" 0
check "focus when it opens again" "$(run_file tty)" "$split_tty"
session_screenshot again

check "missing parts of the interface" \
  "$(grep -E 'No such (method|signal|slot)' "$out/session.log")" ""

session_stop
exit "$failed"
