#pragma once

#include <QIcon>
#include <QString>
#include <QStringView>

class QAction;
class QMenu;
class QWidget;
class TerminalWidget;

namespace qhostty {

// The icon for a Ghostty action such as "new_split:right". Empty if the action
// has none, or if the icon theme does not have it.
[[nodiscard]] QIcon iconForAction(QStringView action);

// The translated text for menus. Empty if no menu has the action.
[[nodiscard]] QString labelForAction(QStringView action);

// The owner itself if it is a terminal, or the active one of a window. Can be
// nullptr.
[[nodiscard]] TerminalWidget* terminalOf(QWidget* owner);

// Adds an entry that runs the Ghostty action in the terminal of the owner. When
// the menu opens, the entry shows the present keybind.
QAction* addBindingAction(QMenu* menu, QWidget* owner, const QString& action);

}  // namespace qhostty
