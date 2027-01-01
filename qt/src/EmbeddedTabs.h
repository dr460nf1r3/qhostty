#pragma once

#include "Notifications.h"
#include "TabSet.h"
#include "TerminalStart.h"

#include <QAction>
#include <QList>
#include <QPointer>
#include <QTabWidget>

#include <memory>
#include <optional>

#include <ghostty_ext.h>

class GhosttyApp;
class PanelBackground;
class QKeyEvent;
class TerminalTab;
class TerminalWidget;

// Terminal tabs in the window of another application, for the KPart. Always
// has a tab, until the last terminal closes.
class EmbeddedTabs final : public QTabWidget, private TabHost {
  Q_OBJECT

 public:
  // The tabs have no parent until the host inserts them. Before that, the host
  // can find the first terminal with focusWidget(), and keeps its own focus.
  explicit EmbeddedTabs(std::shared_ptr<GhosttyApp> app,
                        const QWidget* host = nullptr);
  ~EmbeddedTabs() override;

  // The tabs that contain the terminal, or null.
  [[nodiscard]] static EmbeddedTabs* of(const QWidget* terminal);

  // Set what the first terminal runs. Do nothing after its start.
  void showShell(const QString& directory);
  void startProgram(const QString& program, const QStringList& arguments);

  void openTab(const QString& directory);
  void openInheritedTab();
  void sendInput(const QString& text);

  // The process IDs of the current terminal. 0 means no shell, and -1 means
  // that only the shell runs.
  [[nodiscard]] int shellPid() const;
  [[nodiscard]] int foregroundPid() const;
  [[nodiscard]] QString foregroundName() const;
  [[nodiscard]] QString workingDirectory() const;
  [[nodiscard]] QString currentTitle() const;

  [[nodiscard]] bool inheritsWorkingDirectory() const;
  [[nodiscard]] bool hasBlur() const;

  // The host shows the alerts for activity or silence.
  void setMonitored(Notifications::Event event, bool enabled);
  // Returns false if the host does not want the alert.
  bool forwardAlert(Notifications::Event event);

  // Actions of the host for the context menu.
  void setHostActions(const QList<QAction*>& actions);
  [[nodiscard]] QList<QAction*> hostActions() const;

  std::optional<bool> handleAction(TerminalWidget* source,
                                   const ghostty_action_s& action);
  // Native tabs keep the window of the host unchanged, but cannot show what is
  // behind it.
  [[nodiscard]] bool hasNativeTabs() const;
  void mergeNativeTabs();
  // True if the terminal gets the key instead of a shortcut of the host.
  bool overridesShortcut(QKeyEvent* event);

 signals:
  void shortcutOverride(QKeyEvent* event, bool& override);
  void workingDirectoryChanged(const QString& directory);
  void currentTitleChanged(const QString& title);
  void activityDetected();
  void silenceDetected();
  void lastTabClosed();

 private:
  [[nodiscard]] QList<TerminalTab*> tabs() const override;
  [[nodiscard]] int currentTabIndex() const override;
  void setCurrentTab(int index) override;
  void moveTab(int from, int to) override;
  void setTabTitle(int index, const QString& title) override;
  void openNewTab(const qhostty::TerminalStart& start) override;
  void moveToNewTab(TerminalWidget* terminal) override;
  void discardTab(TerminalTab* tab) override;
  void closeEmpty() override;
  void presentCurrentTab() override;

  // Shows the status of the tab as an icon and in the tooltip.
  void updateTabStatus(int index);
  void addTerminalTab(TerminalTab* tab, const QWidget* host);
  [[nodiscard]] bool hasFocusInside() const;
  void updateCurrentTab();
  void applyMonitors();
  [[nodiscard]] TerminalWidget* currentTerminal() const;

  std::shared_ptr<GhosttyApp> m_app;
  TabSet m_tabSet;
  PanelBackground* m_background;
  QList<QPointer<QAction>> m_hostActions;
  bool m_activityMonitored = false;
  bool m_silenceMonitored = false;
};
