#pragma once

#include <QString>

class QDropEvent;
class QMimeData;
class TerminalWidget;

namespace qhostty {

// The shell input that changes to the folder, or an empty string if the
// path has control characters. The shell would run these as keys.
[[nodiscard]] QString changeDirectoryInput(const QString& path);

// True if the data has files or folders and nothing else.
[[nodiscard]] bool hasOnlyLocalFiles(const QMimeData& mime);

// Asks what to do with the dropped files: paste the paths, change the folder,
// and with KIO also copy, move or link them to the folder of the terminal.
void showFileDropMenu(TerminalWidget* terminal, const QDropEvent& event);

}  // namespace qhostty
