#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

class QMenu;
class QWidget;

namespace qhostty {

// The splits of a tab under a name. Ghostty has no such option, so the
// layouts are in the settings of Qhostty.
struct Layout {
  QString name;
  // See TerminalTab::saveLayout.
  QJsonObject tab;

  bool operator==(const Layout&) const = default;
};

[[nodiscard]] QList<Layout> loadLayouts();
// False if the settings cannot be written.
[[nodiscard]] bool saveLayouts(const QList<Layout>& layouts);

// Adds a submenu that opens, saves and removes layouts. It is filled when it
// opens, for the window of the owner.
void addLayoutMenu(QMenu* menu, const QWidget* owner);

}  // namespace qhostty
