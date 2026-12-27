#include "TextPatterns.h"

#include "SettingsArray.h"

namespace qhostty {
namespace {

const QString arrayKey = QStringLiteral("TextPatterns");
const QString nameKey = QStringLiteral("Name");
const QString patternKey = QStringLiteral("Pattern");

}  // namespace

QList<TextPattern> loadTextPatterns() {
  return readSettingsArray(arrayKey, [](const QSettings& settings) {
    return TextPattern{settings.value(nameKey).toString(),
                       settings.value(patternKey).toString()};
  });
}

bool saveTextPatterns(const QList<TextPattern>& patterns) {
  return writeSettingsArray(
      arrayKey, patterns, [](QSettings& settings, const TextPattern& pattern) {
        settings.setValue(nameKey, pattern.name);
        settings.setValue(patternKey, pattern.pattern);
      });
}

}  // namespace qhostty
