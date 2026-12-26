#include "settings/SettingsPages.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonValue>

#include <utility>

namespace qhostty {
namespace {

// The titles in hints.json, for translation.
[[maybe_unused]] constexpr const char* titles[] = {
    QT_TRANSLATE_NOOP("SettingsCategory", "Fonts"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Bold and Italic"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Rendering"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Colors and Theme"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Background"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Shaders"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Palette"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Splits"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Cursor"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Window"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Size and State"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Tabs"),
    QT_TRANSLATE_NOOP("SettingsCategory", "New Windows, Tabs and Splits"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Keyboard and Mouse"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Mouse"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Clipboard"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Paste"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Access by Programs"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Shell and Commands"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Scrollback"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Closing"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Links"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Bell and Notifications"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Finished Commands"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Messages of Programs"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Quick Terminal"),
    QT_TRANSLATE_NOOP("SettingsCategory", "System"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Resource Limits"),
};

QString translatedTitle(const QJsonObject& object) {
  const QByteArray title =
      object.value(QStringLiteral("title")).toString().toUtf8();
  return title.isEmpty()
             ? QString()
             : QCoreApplication::translate("SettingsCategory", title);
}

// Returns the page with the longest matching prefix, so "cursor-color" can go
// to the colors while other "cursor-" options go to the cursor. -1 if there is
// none.
qsizetype pageOf(const QString& key, const QJsonArray& categories) {
  qsizetype result = -1;
  qsizetype longest = 0;
  for (qsizetype index = 0; index < categories.size(); ++index) {
    const QJsonArray prefixes =
        categories.at(index)[QStringLiteral("prefixes")].toArray();
    for (const QJsonValue& value : prefixes) {
      const QString prefix = value.toString();
      if (key.startsWith(prefix) && prefix.size() > longest) {
        result = index;
        longest = prefix.size();
      }
    }
  }
  return result;
}

}  // namespace

QList<SettingsPage> settingsPages(const QList<ConfigOption>& options,
                                  const QJsonObject& hints) {
  // The options without a place, in the order of the documentation.
  QStringList remaining;
  for (const ConfigOption& option : options) {
    remaining.append(option.key);
  }

  const QJsonArray categories =
      hints.value(QStringLiteral("categories")).toArray();
  QList<SettingsPage> pages;
  for (const QJsonValue& value : categories) {
    const QJsonObject category = value.toObject();
    SettingsPage page = {translatedTitle(category),
                         category.value(QStringLiteral("icon")).toString(),
                         {}};
    const QJsonArray groups =
        category.value(QStringLiteral("groups")).toArray();
    for (const QJsonValue& groupValue : groups) {
      const QJsonObject group = groupValue.toObject();
      SettingsSection section = {translatedTitle(group), {}, false};
      const QJsonArray keys = group.value(QStringLiteral("options")).toArray();
      for (const QJsonValue& keyValue : keys) {
        // Ghostty can remove or rename an option.
        const QString key = keyValue.toString();
        if (remaining.removeOne(key)) {
          section.keys.append(key);
        }
      }
      if (!section.keys.isEmpty()) {
        page.sections.append(std::move(section));
      }
    }
    pages.append(std::move(page));
  }

  QList<QStringList> advanced(pages.size());
  QStringList other;
  for (const QString& key : std::as_const(remaining)) {
    const qsizetype index = pageOf(key, categories);
    (index < 0 ? other : advanced[index]).append(key);
  }
  for (qsizetype index = 0; index < pages.size(); ++index) {
    if (!advanced.at(index).isEmpty()) {
      // A page with no other section shows its options without a heading.
      const bool only = pages.at(index).sections.isEmpty();
      pages[index].sections.append(
          SettingsSection{{}, advanced.at(index), !only});
    }
  }
  pages.append(
      SettingsPage{QCoreApplication::translate("SettingsCategory", "Other"),
                   QStringLiteral("preferences-other"),
                   {}});
  if (!other.isEmpty()) {
    pages.last().sections.append(SettingsSection{{}, other, false});
  }
  pages.removeIf(
      [](const SettingsPage& page) { return page.sections.isEmpty(); });
  return pages;
}

}  // namespace qhostty
