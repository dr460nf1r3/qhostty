#pragma once

#include <QString>

namespace qhostty {

// Makes clipboard text safe to show in a confirmation dialog: control and
// invisible characters, such as bidirectional overrides, are visible, and
// a note tells how much of a long text is not shown.
[[nodiscard]] QString clipboardPreview(const QString& text);

}  // namespace qhostty
