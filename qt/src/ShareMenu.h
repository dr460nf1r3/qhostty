#pragma once

#include <QString>

class QAction;
class QMenu;

namespace qhostty {

// Inserts the KDE share menu for the file, or for the text if the path is
// empty. Returns null if there is nothing to share, or in builds without
// Purpose.
QMenu* addShareMenu(QMenu* menu,
                    QAction* before,
                    const QString& path,
                    const QString& text);

}  // namespace qhostty
