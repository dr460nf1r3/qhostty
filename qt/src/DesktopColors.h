#pragma once

#include <QtCore/qnamespace.h>
#include <QByteArray>
#include <QColor>

namespace qhostty {

// Ghostty options that give the terminal the colors of the desktop: the
// background, text and selection of its text views, the accent color for the
// cursor, and with KColorScheme also the ANSI colors.
[[nodiscard]] QByteArray desktopColorConfig();

// Mixes the color with the text color until it can be read on the background.
[[nodiscard]] QColor readableColor(const QColor& color,
                                   const QColor& background,
                                   const QColor& text);
// The contrast ratio of WCAG, from 1 to 21.
[[nodiscard]] float contrastRatio(const QColor& first, const QColor& second);

// Gives the application light or dark colors, or those of the desktop with
// Unknown. Returns true if the colors changed without a signal of QStyleHints.
bool setApplicationColorScheme(Qt::ColorScheme scheme);

[[nodiscard]] Qt::ColorScheme applicationColorScheme();

}  // namespace qhostty
