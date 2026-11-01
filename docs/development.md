# Development

Qhostty is a set of commits on top of Ghostty. The Qt code is in `qt/`. It uses the embedded C API of Ghostty from `include/ghostty.h`, and `include/ghostty_ext.h` for the functions that this API does not have on Linux.

Each terminal is a `QOpenGLWidget`. Ghostty renders on its own thread, and Qt imports each frame as a DMABUF through EGL. If the import fails, Ghostty copies the frames through system memory instead, which is slower.

## Build

The following is needed to build Qhostty:

- Zig 0.17, CMake 3.25 or newer, Ninja, a C++20 compiler and `tic` from ncurses
- Qt 6.5 or newer with Core, DBus, Gui, Network, OpenGL, OpenGLWidgets, PrintSupport, Widgets and the Linguist tools
- Fontconfig, FreeType, HarfBuzz, libpng, zlib, xkbcommon, xkbcommon-x11, libwayland-client, libxcb, EGL and OpenGL 4.3

If you use Nix, `nix develop` opens a shell with all of them.

On Debian and Ubuntu, the build cannot find bzip2, because `libbz2-dev` does not contain the `bzip2.pc` file that FreeType refers to. Create the file with `Libs: -lbz2` and add its directory to `PKG_CONFIG_PATH`. See `.github/actions/qhostty-build/action.yml` for an example.

To create a debug build, run the tests and start it:

```sh
cd qt
cmake --workflow --preset debug
ctest --preset debug
../build/qt-debug/qhostty
```

To create a release build and pack it as `build/qt-release/qhostty-*.tar.gz`:

```sh
cd qt
cmake --workflow --preset tarball
```

This fails if the locale is not a UTF-8 locale, since some of the Ghostty themes have an emoji in the file name. The tarball can be unpacked to any directory and started with `bin/qhostty`. It does not contain the Qt and KDE libraries, so it only runs on systems with the same versions as the one it was built on.

### Packages

To package Qhostty, build it with the `release` preset and install it to a staging directory:

```sh
DESTDIR="$PWD/pkgroot" cmake --install build/qt-release --prefix /usr
```

By default, this also installs the shell integration, themes, terminfo and syntax files of Ghostty. If another package provides them, set `QHOSTTY_INSTALL_GHOSTTY_RESOURCES=OFF`, otherwise the two packages will conflict.

For Arch Linux, run `makepkg -si` in `packaging/arch`. This builds the latest commit from GitHub and not your local changes. For Nix, run `nix build .#qhostty`.

## KDE libraries

LayerShellQt is required. On systems that do not have version 6.6, set `QHOSTTY_LAYER_SHELL=OFF`. On Wayland, the compositor then decides where the quick terminal is placed. The other libraries are optional. If one of them is not found, Qhostty is built without the feature.

| Library | Feature |
| --- | --- |
| LayerShellQt 6.6 | Position and layer of the quick terminal on Wayland |
| KF6WindowSystem | Background blur, slide effect of the quick terminal, window state on X11 |
| KF6GlobalAccel | Global shortcuts in System Settings |
| KF6KIO | _Open With_, web shortcuts, the menu for dropped files, image previews |
| KF6ColorScheme | Tab colors from the KDE color scheme |
| KF6Notifications | Popup and sound for each type of notification in System Settings |
| KF6Purpose | The share menu |
| KF6Parts | The terminals of Dolphin, Kate and Yakuake |
| PlasmaActivities | New tabs and KRunner results of the current activity |

KRunner, the progress on the taskbar icon and _Keep Computer Awake During Commands_ use D-Bus and do not need a KDE library. Kirigami is not used.

### Blur without KF6WindowSystem

Without KF6WindowSystem, the background is blurred on X11. On Wayland, the `QHOSTTY_GENERIC_WAYLAND_BLUR` option adds blur for compositors that support `ext-background-effect-v1`. It is enabled by default and requires `wayland-scanner` and the private headers of Qt GUI.

Private headers tie the build to one exact version of Qt. If Qt is updated, Qhostty has to be built again. This is not a problem on Nix, which rebuilds a package when its dependencies change. The Arch package disables the option, because Arch Linux updates Qt without rebuilding AUR packages. The rest of Qhostty only uses the public API of Qt.

## Checks

Run the tests before each commit. Qhostty must not link to GTK, which can be checked with:

```sh
! ldd build/qt-debug/qhostty | grep -E 'libgtk|libadwaita'
```

The CI also builds the Arch and Nix packages and starts the Nix package in a virtual machine with Plasma. To run this test locally, you need KVM:

```sh
nix build -L .#qhostty-plasma-test
```

### Test scripts

`qt/dev/run-tests.sh` runs all test suites of `build/qt` at the same time. The suites that need OpenGL run a second time under Xvfb. There is no window manager in Xvfb, so `keepsTabAsTerminalInput` fails there.

`qt/dev/kde-container.sh` creates a Debian system in `/opt/qhostty-dev/kde` and runs Qhostty in a KWin Wayland session in it. No screen is needed. The script has to be run as root and needs debootstrap and about 4 GB of disk space:

```sh
qt/dev/kde-container.sh create
qt/dev/kde-container.sh build
qt/dev/kde-container.sh run scale 1.5
qt/dev/kde-container.sh run input-method kwin pinyin nihao
qt/dev/kde-container.sh run yakuake 0.7
```

The `build` command uses libghostty from `build/qt`, so build Qhostty there first. It builds with the KDE libraries of Debian, which are older than those of Arch Linux. The `yakuake` session checks its results and fails if one is wrong. The other sessions only print what reached the terminal. All of them write screenshots to `/opt/qhostty-dev/kde/qhostty/out`, which have to be checked by hand. OpenGL is rendered in software, so problems of a graphics driver do not show up.

The settings window offers the shaders in `qt/settings/shaders.json`. The file contains the commit and the checksums of [ghostty-shaders](https://github.com/hackrdotsh/ghostty-shaders). To update it, run the following command with the path of a clone, then check that each new shader works:

```sh
qt/dev/update-shaders.py ~/ghostty-shaders
```

Renovate updates the GitHub actions and the Qt version of the CI jobs once a week, in one pull request that is merged when its checks pass. `renovate.json` lists the files it may change. These are only files that Ghostty does not have, because changes to the files of Ghostty would conflict with the daily rebase. Qt stays on 6.8, as the Arch Linux and Nix jobs already build with a newer version. When you add a workflow, add it to `includePaths` in `renovate.json` and to the paths in `qhostty.yml`. Without the second entry, a pull request for it can be merged without a test.

If Zig cannot download its packages behind an HTTP proxy, fetch them with `qt/dev/fetch-zig-packages.sh` and pass the directory to CMake:

```sh
ZIG_GLOBAL_CACHE_DIR=/opt/qhostty-dev/zig-packages qt/dev/fetch-zig-packages.sh
cmake -S qt -B build/qt -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DQHOSTTY_LAYER_SHELL=OFF \
  -DQHOSTTY_ZIG_SYSTEM_DIR=/opt/qhostty-dev/zig-packages/p
```

The packages have to be fetched again when `deps/packages.txt` changes. With `QHOSTTY_ZIG_SYSTEM_DIR`, Ghostty uses the Oniguruma library of the system, so its development files need to be installed as well (`libonig-dev` on Debian and Ubuntu).

### Claude Code cloud sessions

The setup script of the cloud environment installs Qt to `/opt/qt68`, Zig, the Zig packages and the KDE container. Its logs are in `/opt/qhostty-dev/logs`. A part that failed does not stop the session, so check the logs if something is missing. Pass `-DCMAKE_PREFIX_PATH=/opt/qt68` and the `QHOSTTY_ZIG_SYSTEM_DIR` option from above to CMake.

## Releases

`main` is rebased onto the development branch of Ghostty every day and force-pushed. Releases are made from another branch, which contains the Qhostty commits on top of a stable Ghostty release. For Ghostty 1.4.0, this is `release/1.4.0`. New features are committed to `main` first and then cherry-picked to the release branch.

A release is a tag on this branch. It is named after the Ghostty version and a number, for example `1.4.0-qhostty1`. The number is increased when Qhostty changes are released on the same version of Ghostty.

When a tag is pushed, the _Qhostty release_ workflow creates the GitHub release. Its text contains the Ghostty version and the subjects of the commits that are new since the previous tag. Commits for documentation, packaging, CI and tests are left out. To see the text before the tag exists, run:

```sh
.github/scripts/qhostty-release-notes.sh 1.4.0-qhostty6 release/1.4.0
```

The workflow can also be started by hand with the name of a tag. It then replaces the text of an existing release.

When a new version of Ghostty is released, the _Upstream rebase_ workflow creates the first tag for it. The release branch and later tags are created by hand.

## Translations

The translations are in `qt/translations`. To add a language:

1. Add `qhostty_<lang>.ts` to `TS_FILES` in `qt/CMakeLists.txt`.
2. Run `cmake --build build/qt-debug --target update_translations` to create the file.
3. Translate the file with Qt Linguist.

## Website

The GitHub Pages site is in `site/` and is deployed when it changes on `main`. It repeats text and screenshots from the README, so change both.
