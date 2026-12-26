#pragma once

class GhosttyApp;
class MainWindow;
class QMenuBar;

namespace qhostty {

// Adds the menus. Their entries act on the current terminal of the window.
void fillMenuBar(QMenuBar* bar, MainWindow* window, GhosttyApp* app);

// Adds a menu bar for the global menu widget or the title bar button of
// Plasma. Without a global menu, this does nothing: the window itself never
// shows a menu bar.
void addGlobalMenu(MainWindow* window, GhosttyApp* app);

}  // namespace qhostty
