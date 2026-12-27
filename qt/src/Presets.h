#pragma once

#include "Containers.h"
#include "TabColors.h"
#include "TerminalStart.h"

#include <QKeySequence>
#include <QList>
#include <QString>

#include <optional>

class GhosttyApp;
class MainWindow;
class QMenu;
class QWidget;

namespace qhostty {

// A named start setup for a tab. Ghostty has no such option, so the presets
// are in the settings of Qhostty.
struct Preset {
  QString name;
  // Empty means the shell.
  QString command;
  // Empty means the folder of the current tab. In the container, if it does
  // not share the home folder.
  QString directory;
  TabColorRole colorRole = TabColorRole::None;
  // Opens the preset in the current window. Can be empty.
  QKeySequence shortcut = {};
  // Runs the command or the shell in it.
  std::optional<Container> container = std::nullopt;
  // In the container. Empty means its default.
  QString user = {};

  bool operator==(const Preset&) const = default;
};

[[nodiscard]] QList<Preset> loadPresets();
// False if the settings cannot be written.
[[nodiscard]] bool savePresets(const QList<Preset>& presets);

// The first saved preset with this name.
[[nodiscard]] std::optional<Preset> findPreset(const QString& name);
[[nodiscard]] TerminalStart presetStart(const Preset& preset);

// False for a key that types text, which would not reach the terminal.
[[nodiscard]] bool isPresetShortcut(const QKeySequence& shortcut);
// Replaces the shortcuts of the window with those of the saved presets. They
// have priority over the keybinds of Ghostty.
void updatePresetShortcuts(MainWindow* window);

void openPreset(MainWindow* window, const Preset& preset);
// In the last window, or in a new window.
void openPreset(GhosttyApp* app, const Preset& preset);

// Adds a submenu with the presets and the editor. It is filled when it opens,
// for the window of the owner.
void addPresetMenu(QMenu* menu, const QWidget* owner);

// Adds the submenus that open a tab in a place of Dolphin, on an SSH host, in a
// container, and from a layout.
void addNewTabMenus(QMenu* menu, const QWidget* owner);
[[nodiscard]] Preset sshPreset(const QString& host);

}  // namespace qhostty
