#pragma once

#include <QString>
#include <QTextBoundaryFinder>

namespace qhostty {

// The start of the text, with at most this many UTF-16 code units. It does not
// end inside an emoji or another character of more than one unit.
[[nodiscard]] inline QString limitedText(const QString& text,
                                         qsizetype length) {
  if (text.size() <= length) {
    return text;
  }
  QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
  finder.setPosition(length);
  return text.left(finder.isAtBoundary() ? length
                                         : finder.toPreviousBoundary());
}

}  // namespace qhostty
