#include "OpenWith.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QUrl>

#if defined(QHOSTTY_HAS_KIO)
#include <KFileItem>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KIO/OpenFileManagerWindowJob>

#include <QAction>
#include <QMenu>
#include <QPointer>
#endif

namespace qhostty {

#if defined(QHOSTTY_HAS_KIO)
QObject* addOpenWith(QMenu* menu, const QString& path) {
  if (path.isEmpty()) {
    return nullptr;
  }
  const QList<QAction*> before = menu->actions();
  auto* actions = new KFileItemActions(menu);
  actions->setParentWidget(menu->parentWidget());
  actions->setItemListProperties(KFileItemListProperties(
      KFileItemList{KFileItem(QUrl::fromLocalFile(path))}));
  QAction* separator = menu->addSeparator();
  actions->insertOpenWithActionsTo(nullptr, menu, {});

  // KIO makes the menu the parent of the actions.
  for (QAction* action : menu->actions()) {
    if (before.contains(action)) {
      continue;
    }
    if (action != separator) {
      action->setToolTip(path);
    }
    QObject* owner = action;
    if (action->menu() != nullptr) {
      owner = action->menu();
    }
    QObject::connect(actions, &QObject::destroyed, owner,
                     &QObject::deleteLater);
    QObject::connect(actions, &QObject::destroyed, menu,
                     [menu, action = QPointer<QAction>(action)]() {
                       if (action != nullptr) {
                         menu->removeAction(action);
                       }
                     });
  }
  return actions;
}
#else
QObject* addOpenWith(QMenu*, const QString&) {
  return nullptr;
}
#endif

void showInFileManager(const QString& path) {
  const QFileInfo info(path);
  if (!info.exists()) {
    return;
  }
#if defined(QHOSTTY_HAS_KIO)
  if (!info.isDir()) {
    KIO::highlightInFileManager({QUrl::fromLocalFile(path)});
    return;
  }
#endif
  QDesktopServices::openUrl(QUrl::fromLocalFile(
      info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
}

}  // namespace qhostty
