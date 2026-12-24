#pragma once

#include <QtCore/qnamespace.h>
#include <QByteArray>

namespace qhostty {

// Ghostty options that give the terminal the colors of the desktop: the
// background, text and selection of its text views, the accent color for the
// cursor, and with KColorScheme also the ANSI colors.
[[nodiscard]] QByteArray desktopColorConfig();

// Gives the application light or dark colors, or those of the desktop with
// Unknown. Returns true if the colors changed without a signal of QStyleHints.
bool setApplicationColorScheme(Qt::ColorScheme scheme);

[[nodiscard]] Qt::ColorScheme applicationColorScheme();

}  // namespace qhostty
