#!/bin/bash
# Fetches the Zig packages of Ghostty to $ZIG_GLOBAL_CACHE_DIR/p, for the CMake
# option QHOSTTY_ZIG_SYSTEM_DIR. Like nix/build-support/fetch-zig-cache.sh, but
# downloads with curl, because Zig hangs behind some HTTP proxies.
#
# Usage: ZIG_GLOBAL_CACHE_DIR=<dir> qt/dev/fetch-zig-packages.sh
set -euo pipefail

: "${ZIG_GLOBAL_CACHE_DIR:?must be set to the directory to fetch into}"
export ZIG_GLOBAL_CACHE_DIR
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
export work
trap 'rm -rf "${work:?}"' EXIT

grep . "$repo/deps/packages.txt" | awk '{ print NR, $0 }' > "$work/list"
# shellcheck disable=SC2016
xargs -P 8 -L 1 sh -c '
  mkdir "$work/$1"
  curl -sSfL --retry 4 --retry-all-errors -m 120 -o "$work/$1/${2##*/}" "$2"
' _ < "$work/list"

while read -r number url; do
  echo "s|$url|file://$work/$number/${url##*/}|"
done < "$work/list" > "$work/local.sed"
sed -f "$work/local.sed" "$repo/deps/packages.txt" > "$work/packages.txt"
sed -f "$work/local.sed" "$repo/deps/packages.json" > "$work/packages.json"
ZIG_ZON_JSON=$work/packages.json \
  "$repo/nix/build-support/fetch-zig-cache.sh" "$work/packages.txt"
