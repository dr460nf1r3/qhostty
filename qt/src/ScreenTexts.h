#pragma once

#include "TextPatterns.h"

#include <QList>
#include <QString>

#include <ghostty.h>

namespace qhostty {

// A text on the screen that the user can pick.
struct ScreenText {
  QString text;
  // For the user, for example "Link".
  QString kind;
  // From the icon theme.
  QString icon;
  // A link or a file. The others can only be copied or inserted.
  bool opens = false;
};

// Each text once: first the matches of the patterns, then the links, files,
// Git hashes and IP addresses. In a kind, the last one on the screen is first.
// Relative paths start at the directory. Without one, no file is found by its
// name only.
[[nodiscard]] QList<ScreenText> screenTexts(ghostty_surface_t surface,
                                            const QString& directory,
                                            const QList<TextPattern>& patterns);

}  // namespace qhostty
