#pragma once

#include <QString>

class QMenu;
class QObject;

namespace qhostty {

// The existing local file or folder that the text names at the offset, or
// an empty string. Relative paths start at the working directory.
[[nodiscard]] QString localPathAt(const QString& text,
                                  qsizetype offset,
                                  const QString& workingDirectory);

// The same for all of the text.
[[nodiscard]] QString localPath(const QString& text,
                                const QString& workingDirectory);

// Adds the KDE "Open With" actions for the path at the end of the menu.
// Delete the returned object to remove them. Builds without KIO add nothing
// and return null.
QObject* addOpenWith(QMenu* menu, const QString& path);

// Opens a folder, or the folder of a file with the file selected. Builds
// without KIO do not select the file.
void showInFileManager(const QString& path);

}  // namespace qhostty
