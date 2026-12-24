#include "settings/SettingsHints.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QStringList>
#include <QtLogging>

#include <algorithm>
#include <utility>

namespace qhostty {
namespace {

bool isHidden(const QString& key, const QJsonObject& hints) {
  if (hints.value(QStringLiteral("shown")).toArray().contains(key)) {
    return false;
  }
  const QJsonArray hidden = hints.value(QStringLiteral("hidden")).toArray();
  return std::any_of(
      hidden.cbegin(), hidden.cend(), [&key](const QJsonValue& value) {
        const QString name = value.toString();
        return name.endsWith(u'-') ? key.startsWith(name) : key == name;
      });
}

// Replaces a text, whose line breaks can be at other places. A newer Ghostty
// can have another text, which then stays.
void replaceText(QString& docs,
                 const QString& text,
                 const QString& replacement) {
  QStringList words = text.split(u' ', Qt::SkipEmptyParts);
  std::transform(words.cbegin(), words.cend(), words.begin(),
                 [](const QString& word) {
                   return QRegularExpression::escape(word);
                 });
  const QRegularExpression pattern(words.join(QStringLiteral("\\s+")));
  const QRegularExpressionMatch match = pattern.match(docs);
  if (match.hasMatch()) {
    docs.replace(match.capturedStart(), match.capturedLength(), replacement);
  }
}

}  // namespace

QJsonObject loadSettingsHints() {
  QFile file(QStringLiteral(":/settings/hints.json"));
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Cannot open the settings hints:" << file.errorString();
    return {};
  }
  QJsonParseError error;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &error);
  if (error.error != QJsonParseError::NoError) {
    qWarning() << "Cannot read the settings hints:" << error.errorString();
  }
  return document.object();
}

QList<ConfigOption> visibleOptions(const QList<ConfigOption>& options,
                                   const QJsonObject& hints) {
  const QJsonObject hiddenValues =
      hints.value(QStringLiteral("hiddenValues")).toObject();
  const QJsonObject corrections =
      hints.value(QStringLiteral("corrections")).toObject();
  QList<ConfigOption> result;
  for (ConfigOption option : options) {
    if (isHidden(option.key, hints)) {
      continue;
    }
    const QJsonArray values = hiddenValues.value(option.key).toArray();
    option.values.removeIf(
        [&values](const QString& value) { return values.contains(value); });
    const QJsonArray pairs = corrections.value(option.key).toArray();
    for (const QJsonValue& pair : pairs) {
      replaceText(option.docs, pair[0].toString(), pair[1].toString());
    }
    result.append(std::move(option));
  }
  return result;
}

}  // namespace qhostty
