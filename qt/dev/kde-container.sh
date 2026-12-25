#!/bin/bash
# A Debian system with KDE Frameworks, KWin, Dolphin, Yakuake, fcitx5 and ibus,
# to test Qhostty in a Plasma Wayland session without a screen. Needs root and
# debootstrap.
#
#   kde-container.sh create           Install the system
#   kde-container.sh build            Build and install Qhostty in it. This uses
#                                     libghostty from build/qt.
#   kde-container.sh run SESSION ...  Run a script from qt/dev/sessions
#   kde-container.sh shell            Open a root shell
#
# Sessions write their logs and screenshots to $QHOSTTY_KDE_ROOT/qhostty/out.
set -euo pipefail

root=${QHOSTTY_KDE_ROOT:-/opt/qhostty-dev/kde}
repo=$(cd "$(dirname "$0")/../.." && pwd)

packages=(
  # Build
  cmake extra-cmake-modules g++ git libbz2-dev libegl-dev libfontconfig-dev
  libfreetype-dev libgl-dev libharfbuzz-dev libkf6colorscheme-dev
  libkf6config-dev libkf6globalaccel-dev libkf6kio-dev libkf6notifications-dev
  libkf6parts-dev libkf6purpose-dev libkf6windowsystem-dev
  libonig-dev libopengl-dev
  libplasmaactivities-dev libpng-dev libwayland-bin libwayland-dev libxcb1-dev
  libxkbcommon-dev libxkbcommon-x11-dev ncurses-bin ninja-build pkg-config
  qt6-base-dev qt6-base-private-dev qt6-l10n-tools qt6-multimedia-dev
  qt6-tools-dev zlib1g-dev
  # Session
  breeze dbus dbus-x11 dolphin fcitx5 fcitx5-chinese-addons
  fcitx5-frontend-qt6 fcitx5-mozc fonts-dejavu-core fonts-noto-cjk
  fonts-noto-core ibus
  ibus-libpinyin imagemagick kio-extras kwin-wayland libegl-mesa0 libgl1-mesa-dri
  libkscreen-bin plasma-integration python3 python3-dbus qt6-svg-plugins
  qt6-wayland xauth
  xdotool xvfb yakuake
)

usage() {
  sed -n '2,/^set /{s/^# \{0,1\}//p}' "$0" >&2
  exit 2
}

enter() {
  mount -t proc proc "$root/proc"
  mount --rbind /dev "$root/dev"
}

create() {
  if [ -e "$root" ]; then
    echo "$root exists already." >&2
    exit 1
  fi
  debootstrap --variant=minbase --include=ca-certificates,eatmydata \
    trixie "$root" http://deb.debian.org/debian
  enter
  DEBIAN_FRONTEND=noninteractive chroot "$root" \
    eatmydata apt-get install -y --no-install-recommends "${packages[@]}"
  chroot "$root" apt-get clean
  chroot "$root" useradd -m tester
  # libghostty comes from the host, so the build needs no Zig.
  printf '#!/bin/sh\nexit 0\n' > "$root/usr/local/bin/zig"
  chmod +x "$root/usr/local/bin/zig"
  mkdir -p "$root"/qhostty/{src,build,install,out}
  chmod 1777 "$root/qhostty/out"
  touch "$root/qhostty/ready"
}

build() {
  local library=$repo/build/qt/ghostty
  if [ ! -e "$library/lib/ghostty-internal.so" ]; then
    echo "Build Qhostty in build/qt first." >&2
    exit 1
  fi
  mkdir -p "$root/qhostty/build/ghostty"
  cp -a "$library/." "$root/qhostty/build/ghostty/"
  chroot "$root" sh -ec '
    export LANG=C.UTF-8
    cmake -S /qhostty/src/qt -B /qhostty/build -G Ninja \
      -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=/usr \
      -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_TESTING=OFF \
      -DQHOSTTY_GENERIC_WAYLAND_BLUR=OFF -DQHOSTTY_LAYER_SHELL=OFF
    cmake --build /qhostty/build
    DESTDIR=/qhostty/install cmake --install /qhostty/build > /dev/null
  '
}

run() {
  local session=${1:?"name of the session is missing"}
  shift
  chroot "$root" runuser -u tester -- \
    env -i PATH=/usr/bin:/bin xvfb-run -a -s '-screen 0 1200x800x24' \
    dbus-run-session -- "/qhostty/src/qt/dev/sessions/$session.sh" "$@"
}

command=${1:-}
case $command in
  create | build | run | shell) ;;
  *) usage ;;
esac
if [ "$(id -u)" != 0 ]; then
  echo "Run this as root." >&2
  exit 1
fi

# The mounts are private to this script and end with it.
if [ -z "${QHOSTTY_KDE_UNSHARED:-}" ]; then
  export QHOSTTY_KDE_UNSHARED=1
  exec unshare --mount --propagation private "$0" "$@"
fi

shift
if [ "$command" = create ]; then
  create
  exit
fi
if [ ! -e "$root/qhostty/ready" ]; then
  echo "Run \"$0 create\" first." >&2
  exit 1
fi
enter
mount --bind "$repo" "$root/qhostty/src"
case $command in
  build) build ;;
  run) run "$@" ;;
  shell) chroot "$root" bash ;;
esac
