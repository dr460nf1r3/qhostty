#include "GlobalMenu.h"

#include "BindingActions.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "OutputMenu.h"
#include "Presets.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QCoreApplication>
#include <QIcon>
#include <QMenu>
#include <QMenuBar>

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("GlobalMenu", text);
}

}  // namespace

void fillMenuBar(QMenuBar* bar, MainWindow* window, GhosttyApp* app) {
  const auto add = [window](QMenu* menu, const char* action) {
    addBindingAction(menu, window, QString::fromLatin1(action));
  };

  QMenu* file = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "File")));
  add(file, "new_window");
  add(file, "new_tab");
  addPresetMenu(file, window);
  addNewTabMenus(file, window);
  file->addSeparator();
  add(file, "close_tab");
  add(file, "close_window");
  add(file, "quit");

  QMenu* edit = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Edit")));
  add(edit, "undo");
  add(edit, "redo");
  edit->addSeparator();
  add(edit, "copy_to_clipboard");
  add(edit, "paste_from_clipboard");
  add(edit, "select_all");
  edit->addSeparator();
  add(edit, "start_search");
  QObject::connect(
      edit->addAction(
          QIcon::fromTheme(QStringLiteral("edit-find")),
          label(QT_TRANSLATE_NOOP("GlobalMenu", "Find in All Tabs…"))),
      &QAction::triggered, window, [window] {
        if (const TerminalTab* tab = window->currentTab()) {
          tab->activeTerminal()->togglePopup(TerminalWidget::Popup::TabSearch);
        }
      });

  addOutputMenu(edit, window);

  QMenu* view = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "View")));
  add(view, "increase_font_size:1");
  add(view, "decrease_font_size:1");
  add(view, "reset_font_size");
  view->addSeparator();
  add(view, "toggle_fullscreen");
  add(view, "toggle_tab_overview");
  add(view, "toggle_command_palette");

  QMenu* split = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Split")));
  add(split, "new_split:right");
  add(split, "new_split:down");
  add(split, "new_split:auto");
  split->addSeparator();
  add(split, "toggle_split_zoom");
  add(split, "equalize_splits");
  add(split, "close_surface");

  QMenu* settings =
      bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Settings")));
  QObject::connect(settings->addAction(iconForAction(u"open_config:settings"),
                                       labelForAction(u"open_config:settings")),
                   &QAction::triggered, app, [app]() { app->showSettings(); });
  add(settings, "open_config");
  add(settings, "reload_config");

  QMenu* help = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Help")));
  QObject::connect(
      help->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                      label(QT_TRANSLATE_NOOP("GlobalMenu", "About Qhostty"))),
      &QAction::triggered, window, [app, window]() { app->showAbout(window); });
}

void addGlobalMenu(MainWindow* window, GhosttyApp* app) {
  auto* bar = new QMenuBar(window);
  if (!bar->isNativeMenuBar()) {
    delete bar;
    return;
  }
  fillMenuBar(bar, window, app);
  window->setMenuBar(bar);
}

}  // namespace qhostty
