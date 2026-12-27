#pragma once

#include <QList>
#include <QString>

namespace qhostty {

// A regular expression of the user for the text picker. Ghostty has no such
// option, so the patterns are in the settings of Qhostty.
struct TextPattern {
  QString name;
  // The first group is the text, if there is one.
  QString pattern;

  bool operator==(const TextPattern&) const = default;
};

[[nodiscard]] QList<TextPattern> loadTextPatterns();
// False if the settings cannot be written.
[[nodiscard]] bool saveTextPatterns(const QList<TextPattern>& patterns);

}  // namespace qhostty
