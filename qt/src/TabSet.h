#pragma once

#include "TerminalStart.h"
#include "TerminalTab.h"

#include <QList>
#include <QObject>
#include <QString>

#include <optional>

#include <ghostty_ext.h>

class GhosttyApp;
class QWidget;
class TerminalWidget;

// The widget that shows the tabs of a TabSet.
class TabHost {
 public:
  // In the order of the tab bar.
  [[nodiscard]] virtual QList<TerminalTab*> tabs() const = 0;
  [[nodiscard]] virtual int currentTabIndex() const = 0;
  virtual void setCurrentTab(int index) = 0;
  virtual void moveTab(int from, int to) = 0;
  virtual void setTabTitle(int index, const QString& title) = 0;
  virtual void openNewTab(const qhostty::TerminalStart& start) = 0;
  // Moves a split to a new tab.
  virtual void moveToNewTab(TerminalWidget* terminal) = 0;
  // Takes the tab out, and deletes it or keeps it for undo.
  virtual void discardTab(TerminalTab* tab) = 0;
  // The last tab is gone.
  virtual void closeEmpty() = 0;
  // Brings the window of the current tab to the front, and focuses the tab.
  virtual void presentCurrentTab() = 0;

 protected:
  ~TabHost() = default;
};

// The tab actions, and when and how tabs close. The same for the windows of
// Qhostty and for the tabs in another application.
class TabSet final : public QObject {
  Q_OBJECT

 public:
  // The questions belong to the window.
  TabSet(GhosttyApp* app, TabHost* host, QWidget* window);

  // Call after the host inserted the tab.
  void attach(TerminalTab* tab);
  // Call when the tab goes to another host.
  void detach(TerminalTab* tab);

  // Handles the tab and split actions. Without a source, the current tab gets
  // the action.
  std::optional<bool> handleAction(TerminalWidget* source,
                                   const ghostty_action_s& action);
  // The tab of the terminal. Without a terminal, the current tab.
  [[nodiscard]] TerminalTab* tabFor(const TerminalWidget* source) const;

  // Without a source, the terminal has the configured defaults.
  void openInheritedTab(const TerminalWidget* source);
  // Asks first if a process still runs. A null tab does nothing.
  void close(TerminalTab* tab);
  // The same, with one question for all tabs.
  void close(ghostty_action_close_tab_mode_e mode, const TerminalTab* source);
  // Closes the tab without a question.
  void remove(TerminalTab* tab);
  void closeIfEmpty();

  // The scope for all tabs is for the whole set: it starts in all tabs, and
  // ends in all tabs.
  static void setInputScope(TerminalTab* tab, TerminalTab::InputScope scope);
  // The other terminals that get the keyboard input of the terminal.
  [[nodiscard]] static QList<TerminalWidget*> inputPeers(
      const TerminalWidget* terminal);

 private:
  bool select(int target);
  bool move(int index, int amount);

  GhosttyApp* m_app;
  TabHost* m_host;
  QWidget* m_window;
  // All tabs have InputScope::Window, also new ones.
  bool m_inputShared = false;
};
