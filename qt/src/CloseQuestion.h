#pragma once

#include <QString>
#include <QStringList>
#include <QtTypes>

class QWidget;

namespace qhostty {

enum class CloseAnswer : quint8 {
  Keep,
  Close,
  CloseAndStopAsking,
};

// Asks before running processes end. While the question is open, the parent
// can be deleted, for example because the process ends. The result is then
// Keep, and the caller must not use the parent. The programs are the names of
// the processes, as far as they are known.
[[nodiscard]] CloseAnswer confirmClose(QWidget* parent,
                                       const QString& title,
                                       const QString& text,
                                       const QStringList& programs);

}  // namespace qhostty
