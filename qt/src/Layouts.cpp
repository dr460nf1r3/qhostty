#include "Layouts.h"

#include "LayoutDialog.h"
#include "MainWindow.h"
#include "SettingsArray.h"
#include "TerminalTab.h"

#include <QCoreApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QMenu>
#include <QPointer>

#include <algorithm>

namespace qhostty {
namespace {

const QString arrayKey = QStringLiteral("Layouts");
const QString nameKey = QStringLiteral("Name");
const QString tabKey = QStringLiteral("Tab");

QString label(const char* text) {
  return QCoreApplication::translate("Layouts", text);
}

QString actionText(const Layout& layout) {
  QString text = layout.name;
  return text.replace(u'&', QStringLiteral("&&"));
}

QIcon layoutIcon() {
  return QIcon::fromTheme(QStringLiteral("view-split-effect"));
}

void saveOrReport(MainWindow* window, const QList<Layout>& layouts) {
  if (!saveLayouts(layouts)) {
    window->showToast(
        label(QT_TRANSLATE_NOOP("Layouts", "Cannot save the layouts")));
  }
}

void askAndSave(MainWindow* window) {
  const QPointer<TerminalTab> tab = window->currentTab();
  if (tab == nullptr) {
    return;
  }
  QStringList names;
  for (const Layout& layout : loadLayouts()) {
    names.append(layout.name);
  }
  auto* dialog = new LayoutDialog(tab->layoutCommands(), names, window);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  QObject::connect(dialog, &QDialog::accepted, window, [dialog, window, tab] {
    if (tab == nullptr) {
      return;
    }
    const Layout layout{dialog->name(),
                        tab->saveLayout(dialog->includesCommands()
                                            ? TerminalTab::Commands::Save
                                            : TerminalTab::Commands::Omit)};
    QList<Layout> layouts = loadLayouts();
    const auto existing = std::find_if(layouts.begin(), layouts.end(),
                                       [&layout](const Layout& candidate) {
                                         return candidate.name == layout.name;
                                       });
    if (existing == layouts.end()) {
      layouts.append(layout);
    } else {
      *existing = layout;
    }
    saveOrReport(window, layouts);
  });
  dialog->open();
}

void fillLayoutMenu(QMenu* menu, const QWidget* owner) {
  menu->clear();
  // A terminal can move to another window.
  auto* window = qobject_cast<MainWindow*>(owner->window());
  if (window == nullptr) {
    return;
  }
  const QList<Layout> layouts = loadLayouts();
  for (const Layout& layout : layouts) {
    QObject::connect(menu->addAction(layoutIcon(), actionText(layout)),
                     &QAction::triggered, window,
                     [window, layout] { window->openTab(layout.tab); });
  }
  if (!layouts.isEmpty()) {
    menu->addSeparator();
  }
  QObject::connect(
      menu->addAction(QIcon::fromTheme(QStringLiteral("document-save")),
                      label(QT_TRANSLATE_NOOP("Layouts", "Save Layout…"))),
      &QAction::triggered, window, [window] { askAndSave(window); });
  if (layouts.isEmpty()) {
    return;
  }
  QMenu* removeMenu =
      menu->addMenu(QIcon::fromTheme(QStringLiteral("edit-delete")),
                    label(QT_TRANSLATE_NOOP("Layouts", "Remove Layout")));
  for (const Layout& layout : layouts) {
    QObject::connect(removeMenu->addAction(layoutIcon(), actionText(layout)),
                     &QAction::triggered, window, [window, layout] {
                       QList<Layout> remaining = loadLayouts();
                       remaining.removeOne(layout);
                       saveOrReport(window, remaining);
                     });
  }
}

}  // namespace

QList<Layout> loadLayouts() {
  return readSettingsArray(arrayKey, [](const QSettings& settings) {
    // A broken entry opens as one terminal.
    return Layout{
        settings.value(nameKey).toString(),
        QJsonDocument::fromJson(settings.value(tabKey).toByteArray()).object()};
  });
}

bool saveLayouts(const QList<Layout>& layouts) {
  return writeSettingsArray(
      arrayKey, layouts, [](QSettings& settings, const Layout& layout) {
        settings.setValue(nameKey, layout.name);
        settings.setValue(
            tabKey, QJsonDocument(layout.tab).toJson(QJsonDocument::Compact));
      });
}

void addLayoutMenu(QMenu* menu, const QWidget* owner) {
  QMenu* layouts =
      menu->addMenu(label(QT_TRANSLATE_NOOP("Layouts", "New Tab from Layout")));
  layouts->setIcon(layoutIcon());
  layouts->setObjectName(QStringLiteral("qhostty-layout-menu"));
  // Without an entry, the global menu of Plasma does not open it.
  fillLayoutMenu(layouts, owner);
  QObject::connect(layouts, &QMenu::aboutToShow, layouts,
                   [layouts, owner] { fillLayoutMenu(layouts, owner); });
}

}  // namespace qhostty
