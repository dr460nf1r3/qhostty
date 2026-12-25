#pragma once

#include <QColor>
#include <QIcon>
#include <QList>
#include <QString>

#include <cstdint>

namespace qhostty {

// A tab color is a role of the color scheme, not a fixed color, so tabs
// follow color scheme changes. With KDE Frameworks, the roles come from
// KColorScheme; without, from QPalette.
enum class TabColorRole : std::uint8_t {
  None,
  Accent,
  Positive,
  Neutral,
  Negative,
  Active,
  Link,
  Visited,
};

// The roles that this build has a color for.
[[nodiscard]] QList<TabColorRole> tabColorRoles();
[[nodiscard]] QString tabColorLabel(TabColorRole role);

// The name in stored settings and sessions. None is empty.
[[nodiscard]] QString tabColorId(TabColorRole role);
[[nodiscard]] TabColorRole tabColorRoleFromId(const QString& id);

// The current color of the role. Invalid if the build has none.
[[nodiscard]] QColor tabColor(TabColorRole role);

// A dot with the color. Null for None.
[[nodiscard]] QIcon tabColorIcon(TabColorRole role);

// The colors for an error and for a warning. Always valid.
[[nodiscard]] QColor errorColor();
[[nodiscard]] QColor warningColor();

// The title color of a background tab with new output, as in Konsole: between
// the normal text and the color for active text.
[[nodiscard]] QColor tabAlertColor(const QColor& text);

}  // namespace qhostty
