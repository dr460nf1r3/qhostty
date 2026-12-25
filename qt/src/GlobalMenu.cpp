#include "GlobalMenu.h"

#include "ActionIcons.h"
#include "GhosttyApp.h"
#include "Layouts.h"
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

void addGlobalMenu(MainWindow* window, GhosttyApp* app) {
  auto* bar = new QMenuBar(window);
  if (!bar->isNativeMenuBar()) {
    delete bar;
    return;
  }

  // The actions have no shortcuts, because those belong to Ghostty.
  const auto add = [window](QMenu* menu, const char* text,
                            const char* binding) {
    QAction* action = menu->addAction(
        iconForAction(QString::fromLatin1(binding)), label(text));
    QObject::connect(action, &QAction::triggered, window, [window, binding]() {
      TerminalTab* tab = window->currentTab();
      if (tab != nullptr && tab->activeTerminal() != nullptr) {
        tab->activeTerminal()->runBindingAction(QString::fromLatin1(binding));
      }
    });
  };

  QMenu* file = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "File")));
  add(file, QT_TRANSLATE_NOOP("GlobalMenu", "New Window"), "new_window");
  add(file, QT_TRANSLATE_NOOP("GlobalMenu", "New Tab"), "new_tab");
  addPresetMenu(file, window);
  addPlacesMenu(file, window);
  addSshMenu(file, window);
  addLayoutMenu(file, window);
  file->addSeparator();
  add(file, QT_TRANSLATE_NOOP("GlobalMenu", "Close Tab"), "close_tab");
  add(file, QT_TRANSLATE_NOOP("GlobalMenu", "Close Window"), "close_window");
  add(file, QT_TRANSLATE_NOOP("GlobalMenu", "Quit"), "quit");

  QMenu* edit = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Edit")));
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Undo Close"), "undo");
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Redo Close"), "redo");
  edit->addSeparator();
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Copy"), "copy_to_clipboard");
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Paste"), "paste_from_clipboard");
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Select All"), "select_all");
  edit->addSeparator();
  add(edit, QT_TRANSLATE_NOOP("GlobalMenu", "Find…"), "start_search");

  addOutputMenu(edit, window);

  QMenu* view = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "View")));
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Increase Font Size"),
      "increase_font_size:1");
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Decrease Font Size"),
      "decrease_font_size:1");
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Reset Font Size"),
      "reset_font_size");
  view->addSeparator();
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Full Screen"),
      "toggle_fullscreen");
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Tab Overview"),
      "toggle_tab_overview");
  add(view, QT_TRANSLATE_NOOP("GlobalMenu", "Command Palette"),
      "toggle_command_palette");

  QMenu* split = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Split")));
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Split Right"), "new_split:right");
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Split Down"), "new_split:down");
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Split Automatically"),
      "new_split:auto");
  split->addSeparator();
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Zoom Split"),
      "toggle_split_zoom");
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Equalize Splits"),
      "equalize_splits");
  add(split, QT_TRANSLATE_NOOP("GlobalMenu", "Close Split"), "close_surface");

  QMenu* settings =
      bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Settings")));
  QObject::connect(
      settings->addAction(QIcon::fromTheme(QStringLiteral("configure")),
                          label(QT_TRANSLATE_NOOP("GlobalMenu", "Settings…"))),
      &QAction::triggered, app, [app]() { app->showSettings(); });
  add(settings, QT_TRANSLATE_NOOP("GlobalMenu", "Open Configuration"),
      "open_config");
  add(settings, QT_TRANSLATE_NOOP("GlobalMenu", "Reload Configuration"),
      "reload_config");

  QMenu* help = bar->addMenu(label(QT_TRANSLATE_NOOP("GlobalMenu", "Help")));
  QObject::connect(
      help->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                      label(QT_TRANSLATE_NOOP("GlobalMenu", "About Qhostty"))),
      &QAction::triggered, window, [app, window]() { app->showAbout(window); });

  window->setMenuBar(bar);
}

}  // namespace qhostty
