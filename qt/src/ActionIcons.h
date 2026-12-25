#pragma once

#include <QIcon>
#include <QStringView>

namespace qhostty {

// The icon for a Ghostty action such as "new_split:right". Empty if the action
// has none, or if the icon theme does not have it.
[[nodiscard]] QIcon iconForAction(QStringView action);

}  // namespace qhostty
