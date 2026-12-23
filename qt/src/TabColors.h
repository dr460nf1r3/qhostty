#pragma once

#include <QColor>
#include <QList>
#include <QString>

namespace qhostty {

// A tab color is a role of the color scheme, not a fixed color, so tabs
// follow color scheme changes. With KDE Frameworks, the roles come from
// KColorScheme; without, from QPalette.
struct TabColorRole {
  QString id;
  QString label;
};

[[nodiscard]] QList<TabColorRole> tabColorRoles();

// The current color of the role, or an invalid color for an unknown role.
[[nodiscard]] QColor tabColor(const QString& id);

// The title color of a background tab with an activity or silence alert.
[[nodiscard]] QColor tabAlertColor();

}  // namespace qhostty
