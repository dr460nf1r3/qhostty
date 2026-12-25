#pragma once

#include "FileLocation.h"
#include "TerminalTab.h"

#include <QList>
#include <QMenu>
#include <QPoint>
#include <QPointer>

class GhosttyApp;
class OutputMonitor;
class TerminalWidget;

// The context menu of a terminal.
class TerminalContextMenu final : public QMenu {
  Q_OBJECT

 public:
  // The terminal is also the parent.
  TerminalContextMenu(GhosttyApp* app,
                      TerminalWidget* terminal,
                      OutputMonitor* monitor);

  void popupAt(const QPoint& globalPosition);
  // The user wants to know when the next command ends. Resets the switch.
  [[nodiscard]] bool takeNotifyNextCommand();

 private:
  void addFileActions();
  void addMonitorActions(OutputMonitor* monitor);
  void addSplitMenu();
  void addTabMenu();
  void addWindowMenu();
  void addInputMenu();
  void setInputScope(TerminalTab::InputScope scope);
  void addConfigMenu();
  // Runs a Ghostty action such as "new_tab".
  QAction* addBindingAction(QMenu* menu,
                            const QString& label,
                            const QString& binding);
  // The configuration can change while Qhostty runs.
  void updateShortcuts();
  // The entries for the text under the pointer.
  void updateActions();

  GhosttyApp* m_app;
  TerminalWidget* m_terminal;
  QList<QAction*> m_bindingActions;
  QAction* m_copyAction = nullptr;
  QAction* m_notifyNextCommandAction = nullptr;
  QAction* m_openAtLineAction = nullptr;
  QAction* m_showInFileManagerAction = nullptr;
  QAction* m_fileActionsEnd = nullptr;
  QAction* m_monitorActivityAction = nullptr;
  QAction* m_monitorSilenceAction = nullptr;
  QAction* m_keepAwakeAction = nullptr;
  QAction* m_undoAction = nullptr;
  QAction* m_redoAction = nullptr;
  QPointer<QMenu> m_webShortcutsMenu;
  QPointer<QObject> m_openWith;
  QPointer<QMenu> m_shareMenu;
  QPoint m_position;
  // Under the pointer.
  qhostty::FileLocation m_file;
};
