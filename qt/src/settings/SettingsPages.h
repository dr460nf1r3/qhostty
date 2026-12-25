#pragma once

#include "settings/ConfigSchema.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace qhostty {

struct SettingsSection {
  // Translated. Empty if the section needs no heading.
  QString title;
  QStringList keys;
  // Holds the options that no group names, also the ones of a newer Ghostty.
  bool advanced = false;
};

struct SettingsPage {
  // Translated.
  QString title;
  QString icon;
  QList<SettingsSection> sections;
};

// Puts each option on one page, with "categories" of the settings hints:
//   prefixes  The options of the page. The longest prefix wins.
//   groups    The sections, with the names of their options in order.
// Pages without options are left out.
[[nodiscard]] QList<SettingsPage> settingsPages(
    const QList<ConfigOption>& options,
    const QJsonObject& hints);

}  // namespace qhostty
