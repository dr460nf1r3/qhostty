#pragma once

#include <QString>
#include <QTextBoundaryFinder>
#include <QTextDocument>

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

// The text for a tool tip. Qt shows a text that looks like HTML as HTML, but
// the programs in the terminal choose these texts.
[[nodiscard]] inline QString plainToolTip(const QString& text) {
  return Qt::mightBeRichText(text) ? Qt::convertFromPlainText(text) : text;
}

}  // namespace qhostty
