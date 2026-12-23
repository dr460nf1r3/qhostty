#pragma once

#include "Presets.h"

#include <QList>
#include <QString>

namespace qhostty {

// The places of Dolphin and the KDE file dialogs, as presets. A place on an
// SSH server connects to it. Hidden places and other protocols are left out.
[[nodiscard]] QList<Preset> placePresets(const QString& bookmarkFile);
// The places of the user.
[[nodiscard]] QList<Preset> placePresets();

}  // namespace qhostty
