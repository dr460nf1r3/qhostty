#pragma once

class QMenu;
class QWidget;

namespace qhostty {

// Adds a submenu to save, print and copy the terminal output, and to go to
// other commands. The owner is a terminal, or a window with a current one.
void addOutputMenu(QMenu* menu, QWidget* owner);

}  // namespace qhostty
