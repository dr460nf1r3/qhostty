# <img src="/qt/resources/icons/qhostty.svg" alt="" width="40" align="top"> Qhostty

[![Build](https://github.com/dr460nf1r3/qhostty/actions/workflows/qhostty.yml/badge.svg?branch=main)](https://github.com/dr460nf1r3/qhostty/actions/workflows/qhostty.yml)
[![Packages](https://github.com/dr460nf1r3/qhostty/actions/workflows/qhostty-packages.yml/badge.svg?branch=main)](https://github.com/dr460nf1r3/qhostty/actions/workflows/qhostty-packages.yml)
[![Latest release](https://img.shields.io/github/v/release/dr460nf1r3/qhostty?label=release)](https://github.com/dr460nf1r3/qhostty/releases/latest)
[![AUR version](https://img.shields.io/aur/version/qhostty?label=AUR)](https://aur.archlinux.org/packages/qhostty)
[![License: MIT](https://img.shields.io/github/license/dr460nf1r3/qhostty)](/LICENSE)

Qhostty is a Qt 6 frontend for the [Ghostty](https://ghostty.org/) terminal, written for KDE Plasma. It uses the terminal core, the renderer and the configuration file of Ghostty. The windows, tabs, menus and dialogs are Qt widgets, so they follow the style and color scheme set in System Settings. GTK and libadwaita are not needed.

Qhostty is experimental and is not affiliated with the Ghostty project. It is rebased onto the development branch of Ghostty every day, so it also gets changes that are not part of a Ghostty release. Development targets Plasma on Wayland. X11 is supported as well.

[Install](#install) · [First steps](#first-steps) · [Features](#features) · [Dolphin, Kate and Yakuake](#dolphin-kate-and-yakuake) · [Known issues](#known-issues) · [Development](/docs/development.md)

![Qhostty window with two tabs, a blurred background and the open context menu](/docs/screenshots/main-window.png)

## Install

### Arch Linux

Install the [`qhostty`](https://aur.archlinux.org/packages/qhostty) package for the latest release, or [`qhostty-git`](https://aur.archlinux.org/packages/qhostty-git) for the latest commit. Both are in the AUR, and [Chaotic-AUR](https://aur.chaotic.cx/stats/search?search=qhostty&repo=chaotic-aur) provides them as binary packages. Once [Chaotic-AUR has been set up](https://aur.chaotic.cx/docs), run:

```sh
sudo pacman -S qhostty
```

`qhostty-git` conflicts with the `ghostty` package, because both install the shell integration, themes and syntax files to the same paths.

### NixOS and Nix

[Chaotic-Nyx](https://github.com/chaotic-cx/nyx) builds the latest commit as `qhostty_git` and has a binary cache. [Add Nyx to your flake](https://github.com/chaotic-cx/nyx#readme), then add the package:

```nix
environment.systemPackages = [ pkgs.qhostty_git ];
```

If you use Home Manager, Nyx also provides a [module](https://github.com/chaotic-cx/nyx/blob/main/modules/home-manager/qhostty.nix). It installs the package, writes the configuration and themes, and enables the shell integration and the [background service](#background-service):

```nix
chaotic.qhostty = {
  enable = true;
  settings = {
    theme = "catppuccin-mocha";
    font-size = 10;
  };
};
```

The module cannot be used together with `programs.ghostty`, since both write `ghostty/config`.

To run Qhostty without installing it, use the flake of this repository. This compiles Qhostty from source:

```sh
nix run github:dr460nf1r3/qhostty#qhostty
```

The default package of the flake is the GTK version of Ghostty, so do not leave out `#qhostty`.

### Other distributions

There are no packages for other distributions. See [Build](/docs/development.md#build) for the dependencies and the build commands.

## First steps

Qhostty reads the configuration of Ghostty from `~/.config/ghostty/config.ghostty`, or from `~/.config/ghostty/config` if that file does not exist. If you already use Ghostty, there is nothing to migrate. To change an option, edit the file or right-click in the terminal and select _Settings…_. The settings window keeps the comments and the order of the file, and checks the result before saving it.

Settings that Ghostty does not have are stored in `~/.config/dr460nf1r3/io.github.dr460nf1r3.qhostty.conf`, since Ghostty would report them as errors in its own file. These are the presets, saved layouts, tab color rules, tab title formats and text patterns, and the options that Qhostty adds to the menus, such as _Show Split Headers_. The file is created when you change one of them for the first time, and Qhostty writes it, so there is no need to edit it. If you delete the file, the presets and layouts are lost. To use the same setup on another computer, copy both files.

The page _Colors and Theme_ has a list of shaders for `custom-shader`. They come from [ghostty-shaders](https://github.com/hackrdotsh/ghostty-shaders) and are not part of Qhostty, because many of them do not have a free license. Qhostty downloads a shader from GitHub when you select it, and saves it to `~/.config/ghostty/shaders`. You can also enter the path of any other shader.

![Settings window of Qhostty with the Colors and Theme page](/docs/screenshots/settings.png)

To make Dolphin and other KDE applications open Qhostty as the terminal, select it in _System Settings > Default Applications > Terminal emulator_.

The following commands control an instance that is already running:

| Command | Action |
| --- | --- |
| `qhostty +new-window` | Open a window |
| `qhostty +new-tab` | Open a tab |
| `qhostty +new-split` | Split the terminal that runs the command. See `qhostty +new-split --help` |
| `qhostty +toggle-quick-terminal` | Show or hide the quick terminal |

The options of Ghostty can be added to the first three commands. They only apply to the new window, tab or split, and to the tabs and splits that are opened from it. They are kept when the configuration is reloaded:

```sh
qhostty +new-window --theme="Catppuccin Latte" --font-size=16
```

Options for the whole application, such as `quit-after-last-window-closed` or a `global:` keybind, have no effect there.

Qhostty does not look for new versions by itself. _Check for Updates_ in the _About Qhostty_ window and in the command palette asks GitHub for the latest release and shows a link to it. The update itself is left to the package manager.

The default keybinds are those of Ghostty, with the following exceptions, which follow Konsole or avoid the shortcuts of Plasma:

| Shortcut | Action |
| --- | --- |
| F11 | Toggle fullscreen |
| Ctrl+Shift+, | Open the settings |
| Ctrl+Alt+Shift+, | Reload the configuration |
| Ctrl+( and Ctrl+) | Split to the right or down |
| Ctrl+Alt+Shift+arrow keys | Resize the split |
| F3 and Shift+F3 | Go to the next or previous search result |
| Ctrl+Shift+L | List the links on the screen |

![Settings window of Qhostty with the Keyboard and Mouse page](/docs/screenshots/settings-keyboard.png)

Ctrl+Enter is sent to the program in the terminal. To toggle fullscreen with it as in Ghostty, add `keybind = ctrl+enter=toggle_fullscreen` to the configuration. `qhostty +list-keybinds` prints all keybinds.

For a shortcut that works while another application has the focus, add the `global:` prefix to a keybind in the Ghostty configuration. Plasma may ask you to approve the shortcut.

## Features

Unless noted otherwise, these are in the context menu of the terminal.

### Tabs and splits

You can drag tabs and splits to another position or to another window. To move the window, drag the empty part of the tab bar. The tabs are only as wide as their titles. Set `gtk-wide-tabs = true` to make them fill the bar as in Ghostty. The tab overview shows a preview of every tab and has a search field. Ctrl+Tab goes through the tabs in the order of the tab bar by default, and can be switched to last-used order as in Konsole.

A closed tab, split or window can be opened again with _Undo Close_. The programs in it keep running until the time set in `undo-timeout` has passed, which is 5 seconds by default. Terminals whose program has exited cannot be opened again, and closing the last window quits Qhostty unless `quit-after-last-window-closed` is `false`. There is no default shortcut. To add one, bind the `undo` action:

```
undo-timeout = 30s
keybind = ctrl+shift+z=performable:undo
```

A new tab can be opened from a preset, a saved layout, a host in `~/.ssh/config`, a container or a folder from the Places panel of Dolphin. Tabs can have a color, which you set by hand or with rules for the SSH host, the folder, the container or the root user.

A preset has a name, a command, a folder and a tab color, similar to a profile in Konsole. Create as many as you need in _New Tab from Preset > Edit Presets…_. A preset can also have a shortcut, which has priority over the keybinds of Ghostty. To use a preset from a script or a launcher, give its name on the command line. The options `-e` and `--working-directory` have priority over the command and the folder of the preset:

```sh
qhostty +new-tab --preset="Log server"
```

A preset can also open its tab in a container. The command and the folder are then those of the container, and _User_ sets the user in it. Distrobox and Toolbox containers share your home folder and always use your user.

_New Container Tab_ lists the containers of Distrobox and Toolbox, and the Podman, Docker and systemd-nspawn containers that are running. A terminal in a container shows the name of the container in the corner, and its tab gets a color that is always the same for this container. This also works if you enter the container with a command. To disable it, deselect _Tab > Mark Tabs in Containers_.

A systemd-nspawn container is opened with `machinectl shell`, which only works if the container was booted, e.g. with `machinectl start` or `systemd-nspawn --boot`. The shell runs as root unless a preset sets another user, and polkit usually asks for your password.

A background tab shows an icon when a command in it has succeeded or failed. The icon is removed when you open the tab. This requires the shell integration of Ghostty and can be disabled with _Tab > Show Command Results in Background Tabs_.

A program can also report what it is doing with the escape sequence OSC 7501. The background tab then shows if the program is working, is done, has failed, or needs an approval, an answer or a login. The tooltip contains the message of the program. If split headers are enabled, they show the same icon. If the program reports a percentage, the terminal and the taskbar icon show the progress. This does not require the shell integration, but without it, the icon and the progress stay if the program ends without removing its status.

_Find in All Tabs…_ (Ctrl+Alt+Shift+F) searches the text and the scrollback of all tabs and splits of the window. Select a line to go to it.

By default, a tab shows the title that the program sets. To show the folder, the program, the user, the container or the SSH host instead, select _Config > Tab Titles…_. For example, `%d: %n` shows `src: vim`. SSH connections have their own format.

_Split > Show Split Headers_ adds a bar with the title, a zoom button and a close button above each split. You can drag the split by this bar. It is disabled by default.

The _Type In_ menu sends the keyboard input to all splits of a tab or to all tabs of a window.

Windows, tabs, splits and their folders are restored after logging in again. Programs that were running in them are not started again. Set `window-save-state` to `always` to restore them each time Qhostty is started, or to `never` to disable this.

### Plasma

- The quick terminal can slide in from any edge of the screen, and the background can be transparent and blurred.
- KRunner finds open tabs, presets and SSH hosts. This only works while Qhostty is running.
- The taskbar icon shows the progress that a program reports to the terminal.
- Each type of notification has its own entry in System Settings, where you can set the popup and the sound.
- The terminal can take its colors and its font from System Settings. Both are disabled by default.
- New tabs are opened in a window of the current activity.
- _Keep Computer Awake During Commands_ prevents the computer from going to sleep until the command exits.
- The menu bar is available to the Global Menu widget.
- Each terminal can run in its own systemd scope. See `linux-cgroup` in the Ghostty configuration.

### Files and links

Right-click a path in the terminal to open it with another application, show it in the file manager or share it. If the path has a line number, such as `main.cpp:42:7`, the file is opened at that line. This works if the default application for the file is Kate, KWrite, KDevelop, VS Code, Zed or Sublime Text. Other editors open the file without the line.

To use a text on the screen without the mouse, press Ctrl+Shift+L or select _Pick Link or Text…_. This lists web addresses, existing files, Git hashes and IP addresses. Enter opens a link or a file and inserts any other text at the prompt. Ctrl+Enter always inserts the text, and Ctrl+C copies it. A keybind for Ctrl+Shift+L in the configuration has priority over the list.

To list other texts as well, such as ticket numbers, add a regular expression in _Config > Text Patterns…_.

Hold Ctrl over the path of an image to see a preview. Formats that Qt cannot read need the `kio-extras` package.

When you drop files on the terminal, a menu asks if you want to paste the path, change to the folder, or copy, move or link the files. If `ssh` is running in the terminal, the menu has _Send to HOST…_ instead of the file actions. It copies the files to a folder on the host with `scp` in a new split, so you can enter a password there. The split is closed when the copy has finished and stays open if there was an error. `scp` makes a new connection, which does not work if the host can only be reached from another SSH session.

Qhostty can also be the application for `ssh://` links. It asks before connecting, because any web page can contain such a link.

### Terminal

The output can be saved as text or HTML, or printed. You can also jump to the previous or next command and copy the output of the last command, which requires the shell integration of Ghostty.

As in Konsole, the title of a background tab changes its color when there is new output. A tab can also notify you when there is output, when there has been no output for a while, or when a command finishes.

Touchscreens, input methods and screen readers are supported. The command palette and the terminal inspector of Ghostty are available as well.

The interface is translated to German.

## Dolphin, Kate and Yakuake

Dolphin and Kate load their terminal panel from a Konsole plugin with a fixed name, and Yakuake loads its terminals from the same plugin. Qhostty installs a plugin with this name to a separate directory, so it does not replace the one from Konsole. To use it, create `~/.config/plasma-workspace/env/qhostty.sh` with the following content:

```sh
export QT_PLUGIN_PATH="/usr/lib/qhostty/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
```

Then log out and log in again, as Plasma only reads this directory when the session starts. `/usr/lib` is the library directory on Arch Linux and may be different on your system. On NixOS, the directory is `/run/current-system/sw/lib/qhostty/plugins` if the package is in `environment.systemPackages`.

If the application still shows Konsole, run `echo $QT_PLUGIN_PATH` in its terminal. If the output does not contain the directory, the script was not read.

The terminals use the Ghostty configuration, including `background-opacity` and `background-blur`. If there is more than one tab, background tabs show the status of their programs as in Qhostty. New windows and the settings are opened in Qhostty itself.

In Yakuake, the size and position of the window and the shortcuts for its tabs and splits are set in Yakuake. The profiles of Konsole have no effect.

## Background service

Qhostty can run as a systemd user service. The service starts without a window, so a new window does not have to wait for the application to start:

```sh
systemctl --user enable --now app-io.github.dr460nf1r3.qhostty.service
```

By default, Qhostty quits when the last window is closed. Set `quit-after-last-window-closed = false` to keep it running.

On NixOS without the Home Manager module, add the package to `systemd.packages` and `services.dbus.packages`, otherwise systemd and D-Bus will not find the service.

## Known issues

- The title bar is drawn by the desktop. Of the `gtk-titlebar*` options, only `gtk-titlebar-hide-when-maximized` has an effect. The Ghostty options for title bar colors and fonts only change the tab bar.
- There is no secure keyboard entry. On X11, any program can read the keyboard and Qhostty cannot prevent this. On Wayland, the compositor only sends key presses to the focused window.
- On Wayland, the quick terminal needs a compositor that supports the layer shell protocol, which GNOME does not. There, the quick terminal is a normal window and the compositor decides where to place it.

## License

Qhostty is available under the [MIT license](/LICENSE), the same license as Ghostty.
