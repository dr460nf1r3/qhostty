#!/bin/bash
# Runs all test suites at the same time, and those that need OpenGL again under
# Xvfb. keepsTabAsTerminalInput fails there without a window manager.
#
# Usage: qt/dev/run-tests.sh [BUILD DIRECTORY]
set -uo pipefail

build=${1:-$(cd "$(dirname "$0")/../.." && pwd)/build/qt}
cd "$build" || exit 1
logs=$(mktemp -d)
export QHOSTTY_DISABLE_GLOBAL_SHORTCUTS=1

run() {
  local log=$logs/$1.txt
  shift
  timeout 120 "$@" > "$log" 2>&1
  echo "exit status $?" >> "$log"
}

for test in qhostty_*_test; do
  run "$test" env QT_QPA_PLATFORM=offscreen "./$test" &
done
for test in qhostty_{tabs,terminal,window_actions}_test; do
  run "$test-opengl" env QT_QPA_PLATFORM=xcb \
    xvfb-run -a -s '-screen 0 1200x800x24' "./$test" &
done
wait

failed=0
for log in "$logs"/*.txt; do
  status=$(tail -n 1 "$log")
  echo "$(basename "$log" .txt): $status"
  if [ "$status" != "exit status 0" ]; then
    failed=1
    grep -A 3 -E '^(FAIL|QFATAL)|^Received signal' "$log"
  fi
done
echo "Logs: $logs"
exit $failed
