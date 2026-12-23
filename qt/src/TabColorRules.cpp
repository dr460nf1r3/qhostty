#include "TabColorRules.h"

#include <QDir>
#include <QRegularExpression>
#include <QSettings>

namespace qhostty {
namespace {

const QString arrayKey = QStringLiteral("TabColorRules");
const QString kindKey = QStringLiteral("Kind");
const QString patternKey = QStringLiteral("Pattern");
const QString colorKey = QStringLiteral("TabColor");

QString kindId(TabColorRule::Kind kind) {
  switch (kind) {
    case TabColorRule::Kind::Folder:
      return QStringLiteral("folder");
    case TabColorRule::Kind::Root:
      return QStringLiteral("root");
    case TabColorRule::Kind::Host:
      break;
  }
  return QStringLiteral("host");
}

TabColorRule::Kind kindFromId(const QString& id) {
  for (const auto kind :
       {TabColorRule::Kind::Folder, TabColorRule::Kind::Root}) {
    if (kindId(kind) == id) {
      return kind;
    }
  }
  return TabColorRule::Kind::Host;
}

bool matchesWildcard(const QString& pattern,
                     const QString& text,
                     QRegularExpression::PatternOptions options = {}) {
  // The wildcards of QRegularExpression do not match a slash.
  QString expression = QRegularExpression::escape(pattern);
  expression.replace(QStringLiteral("\\*"), QStringLiteral(".*"));
  expression.replace(QStringLiteral("\\?"), QStringLiteral("."));
  return QRegularExpression(QRegularExpression::anchoredPattern(expression),
                            options)
      .match(text)
      .hasMatch();
}

QString folderPattern(const QString& pattern) {
  QString path = pattern;
  if (path == u'~' || path.startsWith(QStringLiteral("~/"))) {
    path.replace(0, 1, QDir::homePath());
  }
  while (path.size() > 1 && path.endsWith(u'/')) {
    path.chop(1);
  }
  return path;
}

}  // namespace

bool TabColorRule::matches(const TabPlace& place) const {
  if (kind == Kind::Root) {
    return place.isRoot;
  }
  if (pattern.isEmpty()) {
    return false;
  }
  if (kind == Kind::Host) {
    return !place.host.isEmpty() &&
           matchesWildcard(pattern, place.host,
                           QRegularExpression::CaseInsensitiveOption);
  }
  // The folder of an SSH client is not where the user works.
  if (!place.host.isEmpty() || place.directory.isEmpty()) {
    return false;
  }
  const QString folder = folderPattern(pattern);
  return matchesWildcard(folder, place.directory) ||
         matchesWildcard(folder == u'/' ? QStringLiteral("/*")
                                        : folder + QStringLiteral("/*"),
                         place.directory);
}

TabColorRules::TabColorRules(QObject* parent) : QObject(parent) {}

void TabColorRules::load() {
  m_rules.clear();
  QSettings settings;
  const int count = settings.beginReadArray(arrayKey);
  for (int index = 0; index < count; ++index) {
    settings.setArrayIndex(index);
    m_rules.append({kindFromId(settings.value(kindKey).toString()),
                    settings.value(patternKey).toString(),
                    tabColorRoleFromId(settings.value(colorKey).toString())});
  }
  settings.endArray();
  emit changed();
}

bool TabColorRules::save(const QList<TabColorRule>& rules) {
  QSettings settings;
  // A shorter array leaves old entries behind.
  settings.remove(arrayKey);
  settings.beginWriteArray(arrayKey, static_cast<int>(rules.size()));
  for (int index = 0; index < rules.size(); ++index) {
    const TabColorRule& rule = rules.at(index);
    settings.setArrayIndex(index);
    settings.setValue(kindKey, kindId(rule.kind));
    settings.setValue(patternKey, rule.pattern);
    settings.setValue(colorKey, tabColorId(rule.colorRole));
  }
  settings.endArray();
  settings.sync();
  m_rules = rules;
  emit changed();
  return settings.status() == QSettings::NoError;
}

TabColorRole TabColorRules::colorFor(const TabPlace& place) const {
  for (const TabColorRule& rule : m_rules) {
    if (rule.matches(place)) {
      return rule.colorRole;
    }
  }
  return TabColorRole::None;
}

}  // namespace qhostty
