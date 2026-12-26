#pragma once

#include <QStringList>
#include <QtTypes>

class QWidget;

namespace qhostty {

// What closes.
enum class CloseScope : quint8 {
  Terminal,
  Tab,
  Tabs,
  Window,
  AllWindows,
};

enum class CloseAnswer : quint8 {
  Keep,
  Close,
  CloseAndStopAsking,
};

// Asks before running processes end. While the question is open, the parent
// can be deleted, for example because the process ends. The result is then
// Keep, and the caller must not use the parent. The programs are the names of
// the processes, as far as they are known.
[[nodiscard]] CloseAnswer askToClose(QWidget* parent,
                                     CloseScope scope,
                                     const QStringList& programs);

}  // namespace qhostty
