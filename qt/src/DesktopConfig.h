#pragma once

#include <QByteArray>

namespace qhostty {

// Ghostty options that come from the settings of the desktop.
struct DesktopConfig {
  // The files of the user win over these.
  QByteArray defaults;
  // Used only if the user sets no font-family.
  QByteArray fontFamily;
  // These win over the files of the user.
  QByteArray overrides;

  bool operator==(const DesktopConfig&) const = default;
};

// No blinking cursor if the desktop has none.
void addDesktopCursor(DesktopConfig& config);
// The fixed-width font of the desktop.
void addDesktopFont(DesktopConfig& config);

}  // namespace qhostty
