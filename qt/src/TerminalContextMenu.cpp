#include "TerminalContextMenu.h"

#include "ActionIcons.h"
#include "ClosedItems.h"
#include "EmbeddedTabs.h"
#include "GhosttyApp.h"
#include "Layouts.h"
#include "MainWindow.h"
#include "OpenWith.h"
#include "OutputMenu.h"
#include "OutputMonitor.h"
#include "Presets.h"
#include "ShareMenu.h"
#include "ShortcutTranslation.h"
#include "SleepInhibitor.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TerminalWidget.h"
#include "WebShortcuts.h"

#include <QAction>
#include <QActionGroup>
#include <QIcon>
#include <QKeySequence>

#include <utility>

TerminalContextMenu::TerminalContextMenu(GhosttyApp* app,
                                         TerminalWidget* terminal,
                                         OutputMonitor* monitor)
    : QMenu(terminal), m_app(app), m_terminal(terminal) {
  setObjectName(QStringLiteral("qhostty-context-menu"));

  m_copyAction =
      addBindingAction(this, tr("Copy"), QStringLiteral("copy_to_clipboard"));
  addBindingAction(this, tr("Paste"), QStringLiteral("paste_from_clipboard"));
  addSeparator();
  QAction* openLink =
      addAction(QIcon::fromTheme(QStringLiteral("internet-services")),
                tr("Open Link…") + u'\t' +
                    TerminalWidget::linkPickerShortcut().toString(
                        QKeySequence::NativeText));
  openLink->setObjectName(QStringLiteral("qhostty-open-link"));
  // After the menu closes, because the menu gives the focus back.
  connect(openLink, &QAction::triggered, m_terminal,
          &TerminalWidget::showLinkPicker, Qt::QueuedConnection);
  addFileActions();
  m_fileActionsEnd = addSeparator();
  addBindingAction(this, tr("Clear"), QStringLiteral("clear_screen"));
  addBindingAction(this, tr("Reset"), QStringLiteral("reset"));

  addSeparator();
  if (!m_app->isEmbedded()) {
    qhostty::addPresetMenu(this, m_terminal);
  }
  addSplitMenu();
  addTabMenu();
  addWindowMenu();
  if (!m_app->isEmbedded()) {
    m_undoAction =
        addBindingAction(this, tr("Undo Close"), QStringLiteral("undo"));
    m_redoAction =
        addBindingAction(this, tr("Redo Close"), QStringLiteral("redo"));
  }
  addInputMenu();
  qhostty::addOutputMenu(this, m_terminal);
  addMonitorMenu(monitor);
  addSeparator();
  addConfigMenu();
  addBindingAction(this, tr("Settings…"),
                   QStringLiteral("open_config:settings"));

  connect(this, &QMenu::aboutToShow, this, &TerminalContextMenu::updateActions);
  connect(this, &QMenu::aboutToHide, m_terminal,
          [this] { m_terminal->setFocus(Qt::PopupFocusReason); });
}

void TerminalContextMenu::popupAt(const QPoint& globalPosition) {
  m_position = globalPosition;
  popup(globalPosition);
}

bool TerminalContextMenu::takeNotifyNextCommand() {
  const bool notify = m_notifyNextCommandAction->isChecked();
  m_notifyNextCommandAction->setChecked(false);
  return notify;
}

void TerminalContextMenu::addMonitorMenu(OutputMonitor* monitor) {
  QMenu* monitorMenu = addMenu(tr("Monitor"));
  monitorMenu->setIcon(QIcon::fromTheme(QStringLiteral("visibility")));
  monitorMenu->setObjectName(QStringLiteral("qhostty-context-monitor-menu"));
  m_notifyNextCommandAction =
      monitorMenu->addAction(QIcon::fromTheme(QStringLiteral("notifications")),
                             tr("Notify on Next Command Finish"));
  m_notifyNextCommandAction->setObjectName(
      QStringLiteral("qhostty-notify-next-command"));
  m_notifyNextCommandAction->setCheckable(true);
  m_monitorActivityAction =
      monitorMenu->addAction(QIcon::fromTheme(QStringLiteral("visibility")),
                             tr("Monitor for Activity"));
  m_monitorActivityAction->setCheckable(true);
  connect(m_monitorActivityAction, &QAction::toggled, monitor,
          &OutputMonitor::setActivityEnabled);
  m_monitorSilenceAction = monitorMenu->addAction(
      QIcon::fromTheme(QStringLiteral("notifications-disabled")),
      tr("Monitor for Silence"));
  m_monitorSilenceAction->setCheckable(true);
  connect(m_monitorSilenceAction, &QAction::toggled, monitor,
          &OutputMonitor::setSilenceEnabled);

  m_keepAwakeAction = monitorMenu->addAction(
      QIcon::fromTheme(QStringLiteral("system-suspend-inhibited")),
      tr("Keep Computer Awake During Commands"));
  m_keepAwakeAction->setObjectName(QStringLiteral("qhostty-keep-awake"));
  m_keepAwakeAction->setCheckable(true);
  connect(m_keepAwakeAction, &QAction::triggered, this, [this](bool checked) {
    m_app->sleepInhibitor()->setWatched(m_terminal, checked);
  });
}

void TerminalContextMenu::addFileActions() {
  m_openAtLineAction =
      addAction(QIcon::fromTheme(QStringLiteral("document-edit")), QString());
  m_openAtLineAction->setObjectName(QStringLiteral("qhostty-open-at-line"));
  connect(m_openAtLineAction, &QAction::triggered, this,
          [this] { qhostty::openFile(m_file); });
  m_showInFileManagerAction = addAction(
      QIcon::fromTheme(QStringLiteral("system-file-manager-symbolic")),
      QString());
  m_showInFileManagerAction->setObjectName(
      QStringLiteral("qhostty-show-in-file-manager"));
  connect(m_showInFileManagerAction, &QAction::triggered, this, [this] {
    qhostty::showInFileManager(m_showInFileManagerAction->data().toString());
  });
}

void TerminalContextMenu::addSplitMenu() {
  QMenu* splitMenu = addMenu(tr("Split"));
  splitMenu->setIcon(QIcon::fromTheme(QStringLiteral("view-split-left-right")));
  splitMenu->setObjectName(QStringLiteral("qhostty-context-split-menu"));
  addBindingAction(splitMenu, tr("Change Title…"),
                   QStringLiteral("prompt_surface_title"));
  addBindingAction(splitMenu, tr("Split Up"), QStringLiteral("new_split:up"));
  addBindingAction(splitMenu, tr("Split Down"),
                   QStringLiteral("new_split:down"));
  addBindingAction(splitMenu, tr("Split Left"),
                   QStringLiteral("new_split:left"));
  addBindingAction(splitMenu, tr("Split Right"),
                   QStringLiteral("new_split:right"));
  addBindingAction(splitMenu, tr("Split Automatically"),
                   QStringLiteral("new_split:auto"));
  QAction* moveToTab =
      splitMenu->addAction(QIcon::fromTheme(QStringLiteral("tab-detach")),
                           tr("Move Split to New Tab"));
  moveToTab->setObjectName(QStringLiteral("qhostty-move-split-to-tab"));
  // After the menu closes, because this moves the parent of the menu.
  connect(moveToTab, &QAction::triggered, m_terminal,
          &TerminalWidget::newTabRequested, Qt::QueuedConnection);
  QList<QAction*> needSplits{moveToTab};
  if (!m_app->isEmbedded()) {
    QAction* moveToWindow =
        splitMenu->addAction(QIcon::fromTheme(QStringLiteral("window-new")),
                             tr("Move Split to New Window"));
    moveToWindow->setObjectName(QStringLiteral("qhostty-move-split-to-window"));
    connect(moveToWindow, &QAction::triggered, m_terminal,
            &TerminalWidget::newWindowRequested, Qt::QueuedConnection);
    needSplits.append(moveToWindow);
  }
  connect(splitMenu, &QMenu::aboutToShow, moveToTab, [this, needSplits] {
    for (QAction* action : needSplits) {
      action->setEnabled(m_terminal->splitCount() > 1);
    }
  });
  addBindingAction(splitMenu, tr("Close Split"),
                   QStringLiteral("close_surface"));
  splitMenu->addSeparator();
  QAction* headers = splitMenu->addAction(tr("Show Split Headers"));
  headers->setObjectName(QStringLiteral("qhostty-split-headers"));
  headers->setCheckable(true);
  connect(headers, &QAction::triggered, m_app, &GhosttyApp::setSplitHeaders);
  connect(splitMenu, &QMenu::aboutToShow, headers,
          [this, headers] { headers->setChecked(m_app->splitHeaders()); });
}

void TerminalContextMenu::addTabMenu() {
  QMenu* tabMenu = addMenu(tr("Tab"));
  tabMenu->setIcon(QIcon::fromTheme(QStringLiteral("tab-duplicate")));
  tabMenu->setObjectName(QStringLiteral("qhostty-context-tab-menu"));
  // Some actions need a window of Qhostty.
  const bool standalone = !m_app->isEmbedded();
  if (standalone) {
    addBindingAction(tabMenu, tr("Rename Tab…"),
                     QStringLiteral("prompt_tab_title"));
  }
  addBindingAction(tabMenu, tr("New Tab"), QStringLiteral("new_tab"));
  if (standalone) {
    qhostty::addPlacesMenu(tabMenu, m_terminal);
    qhostty::addSshMenu(tabMenu, m_terminal);
    qhostty::addLayoutMenu(tabMenu, m_terminal);
  }
  addBindingAction(tabMenu, tr("Close Tab"), QStringLiteral("close_tab"));
  if (standalone) {
    addBindingAction(tabMenu, tr("Tab Overview"),
                     QStringLiteral("toggle_tab_overview"));
    tabMenu->addSeparator();
    QAction* lastUsed =
        tabMenu->addAction(tr("Ctrl+Tab Switches in Last-Used Order"));
    lastUsed->setObjectName(QStringLiteral("qhostty-last-used-tab-order"));
    lastUsed->setCheckable(true);
    connect(lastUsed, &QAction::triggered, this,
            [](bool checked) { GhosttyApp::setLastUsedTabOrder(checked); });
    connect(tabMenu, &QMenu::aboutToShow, lastUsed, [lastUsed] {
      lastUsed->setChecked(GhosttyApp::lastUsedTabOrder());
    });
  }
}

void TerminalContextMenu::addWindowMenu() {
  QMenu* windowMenu = addMenu(tr("Window"));
  windowMenu->setIcon(QIcon::fromTheme(QStringLiteral("window")));
  windowMenu->setObjectName(QStringLiteral("qhostty-context-window-menu"));
  addBindingAction(windowMenu, tr("New Window"), QStringLiteral("new_window"));
  if (!m_app->isEmbedded()) {
    addBindingAction(windowMenu, tr("Close Window"),
                     QStringLiteral("close_window"));
  }
}

void TerminalContextMenu::addInputMenu() {
  using Scope = TerminalTab::InputScope;
  QMenu* inputMenu = addMenu(tr("Type In"));
  inputMenu->setIcon(QIcon::fromTheme(QStringLiteral("input-keyboard")));
  inputMenu->setObjectName(QStringLiteral("qhostty-context-input-menu"));
  auto* group = new QActionGroup(inputMenu);
  const auto add = [this, inputMenu, group](const QString& label, Scope scope) {
    QAction* action = inputMenu->addAction(label);
    action->setCheckable(true);
    group->addAction(action);
    connect(action, &QAction::triggered, this,
            [this, scope] { setInputScope(scope); });
    connect(inputMenu, &QMenu::aboutToShow, action, [this, action, scope] {
      const TerminalTab* tab = TerminalTab::tabOf(m_terminal);
      action->setChecked(tab != nullptr && tab->inputScope() == scope);
    });
  };
  add(tr("This Terminal"), Scope::Terminal);
  add(tr("All Splits of This Tab"), Scope::Tab);
  if (!m_app->isEmbedded()) {
    add(tr("All Tabs of This Window"), Scope::Window);
  }
}

void TerminalContextMenu::setInputScope(TerminalTab::InputScope scope) {
  TerminalTab* tab = TerminalTab::tabOf(m_terminal);
  if (tab == nullptr) {
    return;
  }
  auto* window = qobject_cast<MainWindow*>(m_terminal->window());
  if (window != nullptr &&
      (scope == TerminalTab::InputScope::Window ||
       tab->inputScope() == TerminalTab::InputScope::Window)) {
    window->setInputShared(scope == TerminalTab::InputScope::Window);
  }
  tab->setInputScope(scope);
}

void TerminalContextMenu::addConfigMenu() {
  QMenu* configMenu = addMenu(tr("Config"));
  configMenu->setIcon(QIcon::fromTheme(QStringLiteral("document-properties")));
  configMenu->setObjectName(QStringLiteral("qhostty-context-config-menu"));
  QAction* desktopColors = configMenu->addAction(
      QIcon::fromTheme(QStringLiteral("preferences-desktop-color")),
      tr("Colors from Desktop"));
  desktopColors->setObjectName(QStringLiteral("qhostty-desktop-colors"));
  desktopColors->setCheckable(true);
  // After the menu closes, because this changes its palette.
  connect(desktopColors, &QAction::triggered, m_app,
          &GhosttyApp::setUsesDesktopColors, Qt::QueuedConnection);
  connect(configMenu, &QMenu::aboutToShow, desktopColors,
          [this, desktopColors] {
            desktopColors->setChecked(m_app->usesDesktopColors());
          });
  QAction* desktopFont = configMenu->addAction(
      QIcon::fromTheme(QStringLiteral("preferences-desktop-font")),
      tr("Font from Desktop"));
  desktopFont->setObjectName(QStringLiteral("qhostty-desktop-font"));
  desktopFont->setCheckable(true);
  connect(desktopFont, &QAction::triggered, m_app,
          &GhosttyApp::setUsesDesktopFont, Qt::QueuedConnection);
  connect(configMenu, &QMenu::aboutToShow, desktopFont, [this, desktopFont] {
    desktopFont->setChecked(m_app->usesDesktopFont());
  });
  if (!m_app->isEmbedded()) {
    connect(
        configMenu->addAction(QIcon::fromTheme(QStringLiteral("fill-color")),
                              tr("Tab Color Rules…")),
        &QAction::triggered, this,
        [this] { m_app->editTabColorRules(m_terminal->window()); });
    connect(
        configMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-rename")),
                              tr("Tab Titles…")),
        &QAction::triggered, this,
        [this] { m_app->editTabTitles(m_terminal->window()); });
  }
  addBindingAction(configMenu, tr("Open Configuration"),
                   QStringLiteral("open_config"));
  addBindingAction(configMenu, tr("Reload Configuration"),
                   QStringLiteral("reload_config"));
  configMenu->addSeparator();
  connect(configMenu->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                                tr("About Qhostty")),
          &QAction::triggered, this,
          [this] { m_app->showAbout(m_terminal->window()); });
}

QAction* TerminalContextMenu::addBindingAction(QMenu* menu,
                                               const QString& label,
                                               const QString& binding) {
  QAction* action = menu->addAction(qhostty::iconForAction(binding), label);
  action->setData(binding);
  m_bindingActions.append(action);
  connect(action, &QAction::triggered, m_terminal,
          [this, binding] { m_terminal->runBindingAction(binding); });
  return action;
}

void TerminalContextMenu::updateShortcuts() {
  for (QAction* action : std::as_const(m_bindingActions)) {
    // Only the text: a shortcut of the action would conflict with the keybind
    // of Ghostty.
    QString text = action->text().section(u'\t', 0, 0);
    const QKeySequence shortcut = qhostty::shortcutForAction(
        m_terminal->config(), action->data().toString());
    if (!shortcut.isEmpty()) {
      text += u'\t' + shortcut.toString(QKeySequence::NativeText);
    }
    action->setText(text);
  }
}

void TerminalContextMenu::updateActions() {
  updateShortcuts();
  // The host of the panel can also change these.
  const OutputMonitor* monitor = m_terminal->outputMonitor();
  m_monitorActivityAction->setChecked(monitor->isActivityEnabled());
  m_monitorSilenceAction->setChecked(monitor->isSilenceEnabled());
  m_keepAwakeAction->setVisible(SleepInhibitor::isAvailable());
  if (m_undoAction != nullptr) {
    m_undoAction->setVisible(m_app->closedItems()->canUndo());
    m_redoAction->setVisible(m_app->closedItems()->canRedo());
  }
  m_copyAction->setEnabled(
      m_terminal->surface() != nullptr &&
      ghostty_surface_has_selection(m_terminal->surface()));
  delete m_webShortcutsMenu;
  const QString selection = qhostty::selectionText(m_terminal->surface());
  m_webShortcutsMenu =
      qhostty::addWebShortcuts(this, m_openAtLineAction, selection);
  if (const EmbeddedTabs* tabs = EmbeddedTabs::of(m_terminal)) {
    addActions(tabs->hostActions());
  }
  delete m_openWith;
  m_file = m_terminal->fileAt(m_terminal->mapFromGlobal(m_position));
  const QString& path = m_file.path;
  m_openAtLineAction->setVisible(m_file.line > 0);
  m_openAtLineAction->setText(tr("Open at Line %1").arg(m_file.line));
  m_openWith = qhostty::addOpenWith(this, m_openAtLineAction, path);
  delete m_shareMenu;
  m_shareMenu = qhostty::addShareMenu(this, m_fileActionsEnd, path, selection);
  m_showInFileManagerAction->setData(
      path.isEmpty() ? m_terminal->currentDirectory() : path);
  m_showInFileManagerAction->setText(path.isEmpty()
                                         ? tr("Open Folder in File Manager")
                                         : tr("Show in File Manager"));
}
