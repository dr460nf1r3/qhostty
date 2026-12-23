# shellcheck shell=bash
# Starts Qhostty in a KWin Wayland session on the X server of Xvfb. The scripts
# in this directory source it and control the session with xdotool.
#
#   session_start NAME SCALE SETUP [KWIN OPTION]...
#
# SETUP is a shell command that runs in the session before Qhostty. The variables
# SESSION_CONFIG and SESSION_FCITX_PROFILE add to the configuration.
# SESSION_PROGRAM is a program to run instead of Qhostty.

session_start() {
  out=/qhostty/out/$1
  mkdir -p "$out"

  HOME=$(mktemp -d)
  export HOME LANG=C.UTF-8 LIBGL_ALWAYS_SOFTWARE=1 SCALE=$2 SETUP=$3
  export XDG_RUNTIME_DIR=$HOME/run XDG_CONFIG_HOME=$HOME/config
  export XDG_STATE_HOME=$HOME/state XDG_DATA_HOME=$HOME/data
  export XDG_CACHE_HOME=$HOME/cache XDG_CURRENT_DESKTOP=KDE
  export KDE_FULL_SESSION=true KDE_SESSION_VERSION=6
  export QHOSTTY_DISABLE_GLOBAL_SHORTCUTS=1
  export XDG_DATA_DIRS=/qhostty/install/usr/share:/usr/share
  export GHOSTTY_RESOURCES_DIR=/qhostty/install/usr/share/ghostty
  export SESSION_PROGRAM=${SESSION_PROGRAM:-/qhostty/install/usr/bin/qhostty}
  export QT_PLUGIN_PATH=/qhostty/install/usr/lib/qhostty/plugins
  shift 3
  mkdir -p "$HOME"/{config/ghostty,config/fcitx5,state,data,cache}
  mkdir -m 700 "$XDG_RUNTIME_DIR"

  # The shell creates the file "ready" when it starts.
  echo ": > '$HOME/ready'" > "$HOME/bashrc"
  cat > "$XDG_CONFIG_HOME/ghostty/config" << CONFIG
linux-cgroup = never
command = /bin/bash --noprofile --rcfile $HOME/bashrc
window-padding-x = 0
window-padding-y = 0
maximize = true
confirm-close-surface = false
${SESSION_CONFIG:-}
CONFIG
  echo "${SESSION_FCITX_PROFILE:-}" > "$XDG_CONFIG_HOME/fcitx5/profile"
  cat > "$HOME/start" << 'START'
#!/bin/bash
export QT_QPA_PLATFORM=wayland
screen=$(kscreen-doctor -o 2> /dev/null | sed 's/\x1b\[[0-9;]*m//g' |
  awk '/Output:/ { print $3; exit }')
kscreen-doctor "output.$screen.scale.$SCALE"
eval "$SETUP"
"$SESSION_PROGRAM"
START
  chmod +x "$HOME/start"

  kwin_wayland --x11-display "$DISPLAY" --no-lockscreen --width 1200 \
    --height 800 "$@" --exit-with-session "$HOME/start" \
    > "$out/session.log" 2>&1 &
  session_pid=$!
  for _ in {1..60}; do
    [ -e "$HOME/ready" ] && break
    sleep 0.5
  done
  if [ ! -e "$HOME/ready" ]; then
    echo "The terminal did not start, see $out/session.log" >&2
    session_stop
    exit 1
  fi
  sleep 2
  xdotool mousemove 600 400 click 1
  sleep 1
}

session_screenshot() {
  import -window root "$out/$1.png"
}

session_command() {
  xdotool type --delay 20 "$1"
  xdotool key Return
  sleep 2
}

session_stop() {
  kill "$session_pid"
  wait "$session_pid" 2> /dev/null
  return 0
}
