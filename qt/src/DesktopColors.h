#pragma once

#include <QByteArray>

namespace qhostty {

// Ghostty options that give the terminal the colors of the desktop: the
// background, text and selection of its text views, the accent color for the
// cursor, and with KColorScheme also the ANSI colors.
[[nodiscard]] QByteArray desktopColorConfig();

}  // namespace qhostty
