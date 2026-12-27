#include "TerminalContextMenu.h"

#include "BindingActions.h"
#include "ClosedItems.h"
#include "EmbeddedTabs.h"
#include "GhosttyApp.h"
#include "OpenWith.h"
#include "OutputMenu.h"
#include "OutputMonitor.h"
#include "Presets.h"
#include "ShareMenu.h"
#include "SleepInhibitor.h"
#include "TabSet.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TerminalWidget.h"
#include "WebShortcuts.h"

#include <QAction>
#include <QActionGroup>
#include <QIcon>
#include <QKeySequence>

TerminalContextMenu::TerminalContextMenu(GhosttyApp* app,
                                         TerminalWidget* terminal,
                                         OutputMonitor* monitor)
    : QMenu(terminal), m_app(app), m_terminal(terminal) {
  setObjectName(QStringLiteral("qhostty-context-menu"));

  m_copyAction = qhostty::addBindingAction(this, m_terminal,
                                           QStringLiteral("copy_to_clipboard"));
  qhostty::addBindingAction(this, m_terminal,
                            QStringLiteral("paste_from_clipboard"));
  addSeparator();
  addPopup(tr("Pick Link or Text…"), QStringLiteral("edit-select-text"),
           QStringLiteral("qhostty-pick-text"),
           TerminalWidget::Popup::TextPicker);
  if (!m_app->isEmbedded()) {
    addPopup(tr("Find in All Tabs…"), QStringLiteral("edit-find"),
             QStringLiteral("qhostty-find-in-tabs"),
             TerminalWidget::Popup::TabSearch);
  }
  addFileActions();
  m_fileActionsEnd = addSeparator();
  qhostty::addBindingAction(this, m_terminal, QStringLiteral("clear_screen"));
  qhostty::addBindingAction(this, m_terminal, QStringLiteral("reset"));

  addSeparator();
  if (!m_app->isEmbedded()) {
    qhostty::addPresetMenu(this, m_terminal);
  }
  addSplitMenu();
  addTabMenu();
  addWindowMenu();
  if (!m_app->isEmbedded()) {
    m_undoAction =
        qhostty::addBindingAction(this, m_terminal, QStringLiteral("undo"));
    m_redoAction =
        qhostty::addBindingAction(this, m_terminal, QStringLiteral("redo"));
  }
  addInputMenu();
  qhostty::addOutputMenu(this, m_terminal);
  addMonitorMenu(monitor);
  addSeparator();
  addConfigMenu();
  qhostty::addBindingAction(this, m_terminal,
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

void TerminalContextMenu::addPopup(const QString& text,
                                   const QString& icon,
                                   const QString& name,
                                   TerminalWidget::Popup popup) {
  QAction* action = addAction(QIcon::fromTheme(icon),
                              text + u'\t' +
                                  TerminalWidget::popupShortcut(popup).toString(
                                      QKeySequence::NativeText));
  action->setObjectName(name);
  // After the menu closes, because the menu gives the focus back.
  connect(
      action, &QAction::triggered, m_terminal,
      [terminal = m_terminal, popup] { terminal->togglePopup(popup); },
      Qt::QueuedConnection);
}

void TerminalContextMenu::addPreference(QMenu* menu,
                                        const QString& text,
                                        const QString& name,
                                        GhosttyApp::Preference preference) {
  QAction* action = menu->addAction(text);
  action->setObjectName(name);
  action->setCheckable(true);
  connect(action, &QAction::triggered, m_app, [this, preference](bool checked) {
    m_app->setEnabled(preference, checked);
  });
  connect(menu, &QMenu::aboutToShow, action, [this, action, preference] {
    action->setChecked(m_app->isEnabled(preference));
  });
}

void TerminalContextMenu::addSplitMenu() {
  QMenu* splitMenu = addMenu(tr("Split"));
  splitMenu->setIcon(QIcon::fromTheme(QStringLiteral("view-split-left-right")));
  splitMenu->setObjectName(QStringLiteral("qhostty-context-split-menu"));
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("prompt_surface_title"));
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("new_split:up"));
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("new_split:down"));
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("new_split:left"));
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("new_split:right"));
  qhostty::addBindingAction(splitMenu, m_terminal,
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
  qhostty::addBindingAction(splitMenu, m_terminal,
                            QStringLiteral("close_surface"));
  splitMenu->addSeparator();
  addPreference(splitMenu, tr("Show Split Headers"),
                QStringLiteral("qhostty-split-headers"),
                GhosttyApp::Preference::SplitHeaders);
}

void TerminalContextMenu::addTabMenu() {
  QMenu* tabMenu = addMenu(tr("Tab"));
  tabMenu->setIcon(QIcon::fromTheme(QStringLiteral("tab-duplicate")));
  tabMenu->setObjectName(QStringLiteral("qhostty-context-tab-menu"));
  // Some actions need a window of Qhostty.
  const bool standalone = !m_app->isEmbedded();
  if (standalone) {
    qhostty::addBindingAction(tabMenu, m_terminal,
                              QStringLiteral("prompt_tab_title"));
  }
  qhostty::addBindingAction(tabMenu, m_terminal, QStringLiteral("new_tab"));
  if (standalone) {
    qhostty::addNewTabMenus(tabMenu, m_terminal);
  }
  qhostty::addBindingAction(tabMenu, m_terminal, QStringLiteral("close_tab"));
  if (standalone) {
    qhostty::addBindingAction(tabMenu, m_terminal,
                              QStringLiteral("toggle_tab_overview"));
    tabMenu->addSeparator();
    addPreference(tabMenu, tr("Ctrl+Tab Switches in Last-Used Order"),
                  QStringLiteral("qhostty-last-used-tab-order"),
                  GhosttyApp::Preference::LastUsedTabOrder);
    addPreference(tabMenu, tr("Show Command Results in Background Tabs"),
                  QStringLiteral("qhostty-command-status"),
                  GhosttyApp::Preference::CommandStatus);
    addPreference(tabMenu, tr("Mark Tabs in Containers"),
                  QStringLiteral("qhostty-container-marks"),
                  GhosttyApp::Preference::ContainerMarks);
  }
}

void TerminalContextMenu::addWindowMenu() {
  QMenu* windowMenu = addMenu(tr("Window"));
  windowMenu->setIcon(QIcon::fromTheme(QStringLiteral("window")));
  windowMenu->setObjectName(QStringLiteral("qhostty-context-window-menu"));
  qhostty::addBindingAction(windowMenu, m_terminal,
                            QStringLiteral("new_window"));
  if (!m_app->isEmbedded()) {
    qhostty::addBindingAction(windowMenu, m_terminal,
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
    connect(action, &QAction::triggered, this, [this, scope] {
      if (TerminalTab* tab = TerminalTab::tabOf(m_terminal)) {
        TabSet::setInputScope(tab, scope);
      }
    });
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
  connect(
      configMenu->addAction(QIcon::fromTheme(QStringLiteral("code-context")),
                            tr("Text Patterns…")),
      &QAction::triggered, this,
      [this] { m_app->editTextPatterns(m_terminal->window()); });
  qhostty::addBindingAction(configMenu, m_terminal,
                            QStringLiteral("open_config"));
  qhostty::addBindingAction(configMenu, m_terminal,
                            QStringLiteral("reload_config"));
  configMenu->addSeparator();
  connect(configMenu->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                                tr("About Qhostty")),
          &QAction::triggered, this,
          [this] { m_app->showAbout(m_terminal->window()); });
}

void TerminalContextMenu::updateActions() {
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
