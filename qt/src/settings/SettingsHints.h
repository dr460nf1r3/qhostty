#pragma once

#include "settings/ConfigSchema.h"

#include <QJsonObject>
#include <QList>

namespace qhostty {

// The hints of the settings window, qt/settings/hints.json:
//   hidden        Options without an effect in Qhostty. A name that ends in
//                 "-" is a prefix.
//   shown         Exceptions from the prefixes in "hidden".
//   hiddenValues  Values without an effect of their own in Qhostty.
//   corrections   Pairs of a text in the documentation, which is about other
//                 Ghostty apps, and the text that is right for Qhostty.
//   categories    The pages, see settingsPages.
[[nodiscard]] QJsonObject loadSettingsHints();

// The options to show, with only their useful values and with corrected
// documentation.
[[nodiscard]] QList<ConfigOption> visibleOptions(
    const QList<ConfigOption>& options,
    const QJsonObject& hints);

}  // namespace qhostty
