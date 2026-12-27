#include "TabColorRules.h"

#include "SettingsArray.h"

#include <QDir>
#include <QRegularExpression>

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
    case TabColorRule::Kind::Container:
      return QStringLiteral("container");
    case TabColorRule::Kind::Root:
      return QStringLiteral("root");
    case TabColorRule::Kind::Host:
      break;
  }
  return QStringLiteral("host");
}

TabColorRule::Kind kindFromId(const QString& id) {
  for (const auto kind :
       {TabColorRule::Kind::Folder, TabColorRule::Kind::Container,
        TabColorRule::Kind::Root}) {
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
  if (kind == Kind::Container) {
    return place.container && matchesWildcard(pattern, place.container->name);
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
  m_rules = readSettingsArray(arrayKey, [](const QSettings& settings) {
    return TabColorRule{
        kindFromId(settings.value(kindKey).toString()),
        settings.value(patternKey).toString(),
        tabColorRoleFromId(settings.value(colorKey).toString())};
  });
  emit changed();
}

bool TabColorRules::save(const QList<TabColorRule>& rules) {
  const bool saved = writeSettingsArray(
      arrayKey, rules, [](QSettings& settings, const TabColorRule& rule) {
        settings.setValue(kindKey, kindId(rule.kind));
        settings.setValue(patternKey, rule.pattern);
        settings.setValue(colorKey, tabColorId(rule.colorRole));
      });
  m_rules = rules;
  emit changed();
  return saved;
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
