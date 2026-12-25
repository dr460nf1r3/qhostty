#pragma once

#include "TabColors.h"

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
  // Empty means the folder of the current tab.
  QString directory;
  TabColorRole colorRole = TabColorRole::None;
  // Opens the preset in the current window. Can be empty.
  QKeySequence shortcut = {};

  bool operator==(const Preset&) const = default;
};

[[nodiscard]] QList<Preset> loadPresets();
// False if the settings cannot be written.
[[nodiscard]] bool savePresets(const QList<Preset>& presets);

// The first saved preset with this name.
[[nodiscard]] std::optional<Preset> findPreset(const QString& name);
// The folder of the preset without "~", or empty.
[[nodiscard]] QString startDirectory(const Preset& preset);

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

// Adds a submenu with the places of Dolphin.
void addPlacesMenu(QMenu* menu, const QWidget* owner);

// Adds a submenu that connects to the SSH hosts of the user in a new tab.
void addSshMenu(QMenu* menu, const QWidget* owner);
[[nodiscard]] Preset sshPreset(const QString& host);

}  // namespace qhostty
