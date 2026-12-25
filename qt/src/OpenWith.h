#pragma once

#include <QString>

class QAction;
class QMenu;
class QObject;

namespace qhostty {

// Inserts the KDE "Open With" actions for the path into the menu.
// Delete the returned object to remove them. Builds without KIO add nothing
// and return null.
QObject* addOpenWith(QMenu* menu, QAction* before, const QString& path);

// Opens a folder, or the folder of a file with the file selected. Builds
// without KIO do not select the file.
void showInFileManager(const QString& path);

}  // namespace qhostty
