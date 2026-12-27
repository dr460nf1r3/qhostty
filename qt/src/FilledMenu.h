#pragma once

#include <QIcon>
#include <QMenu>
#include <QString>

#include <utility>

namespace qhostty {

struct MenuTexts {
  QString text;
  // From the icon theme.
  QString icon;
  QString objectName;
};

// Adds a submenu that fill(menu) fills each time it opens.
template <typename Fill>
QMenu* addFilledMenu(QMenu* parent, const MenuTexts& texts, Fill fill) {
  QMenu* menu = parent->addMenu(QIcon::fromTheme(texts.icon), texts.text);
  menu->setObjectName(texts.objectName);
  // Without an entry, the global menu of Plasma does not open it.
  fill(menu);
  QObject::connect(menu, &QMenu::aboutToShow, menu,
                   [menu, fill = std::move(fill)] { fill(menu); });
  return menu;
}

}  // namespace qhostty
