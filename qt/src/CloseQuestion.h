#pragma once

#include <QString>

class QWidget;

namespace qhostty {

// Asks before running processes end. While the question is open, the parent
// can be deleted, for example because the process ends. The result is then
// false, and the caller must not use the parent.
[[nodiscard]] bool confirmClose(QWidget* parent,
                                const QString& title,
                                const QString& text);

}  // namespace qhostty
