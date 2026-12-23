#pragma once

class GhosttyApp;
class MainWindow;

namespace qhostty {

// Adds a menu bar for the global menu widget or the title bar button of
// Plasma. Without a global menu, this does nothing: the window itself never
// shows a menu bar.
void addGlobalMenu(MainWindow* window, GhosttyApp* app);

}  // namespace qhostty
