#pragma once

#include "SplitTree.h"
#include "TabColors.h"
#include "TerminalStart.h"

#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <cstdint>
#include <functional>
#include <optional>

#include <ghostty_ext.h>

class GhosttyApp;
class QTimer;
class TabSet;
class TerminalWidget;

class TerminalTab final : public QWidget {
  Q_OBJECT

 public:
  explicit TerminalTab(GhosttyApp* app,
                       QWidget* parent = nullptr,
                       const qhostty::TerminalStart& start = {});
  // Moves the terminal from its tab to a new tab. Returns null for the only
  // terminal of a tab.
  static TerminalTab* moveToNewTab(GhosttyApp* app,
                                   TerminalWidget* terminal,
                                   QWidget* parent);

  static TerminalTab* fromTerminal(GhosttyApp* app,
                                   TerminalWidget* terminal,
                                   QWidget* parent);

  // The splits with their folders, title and color, for the next session.
  [[nodiscard]] QJsonObject saveState() const;
  enum class Commands : std::uint8_t {
    Omit,
    Save,
  };
  // The same as saveState, and optionally the commands that run now.
  [[nodiscard]] QJsonObject saveLayout(Commands commands) const;
  // The commands that a layout can start again.
  [[nodiscard]] QStringList layoutCommands() const;
  static TerminalTab* restore(GhosttyApp* app,
                              QWidget* parent,
                              const QJsonObject& state,
                              const qhostty::OwnConfigPointer& ownConfig);

  [[nodiscard]] TerminalWidget* activeTerminal() const { return m_active; }
  // From left to right and top to bottom.
  [[nodiscard]] QList<TerminalWidget*> terminals() const;
  [[nodiscard]] QString title() const;
  void setTitleOverride(const QString& title);
  // Marks the tab in the tab bar.
  // The color from the user, else the one from the rules.
  [[nodiscard]] qhostty::TabColorRole colorRole() const {
    return m_colorRole != qhostty::TabColorRole::None ? m_colorRole
                                                      : m_ruleColorRole;
  }
  [[nodiscard]] qhostty::TabColorRole userColorRole() const {
    return m_colorRole;
  }
  void setColorRole(qhostty::TabColorRole role);
  [[nodiscard]] bool outputAlert() const { return m_outputAlert; }
  void setOutputAlert(bool alert);
  // Of all splits. None while the user sees the tab.
  [[nodiscard]] qhostty::CommandStatus commandStatus() const {
    return m_commandStatus;
  }
  // Explains the status.
  [[nodiscard]] const QString& statusText() const { return m_statusText; }
  bool present(TerminalWidget* terminal);

  // The new terminal inherits from the source what the start does not set.
  TerminalWidget* newSplit(TerminalWidget* source,
                           ghostty_action_split_direction_e direction,
                           const qhostty::TerminalStart& start = {});
  bool moveTerminal(TerminalWidget* terminal,
                    TerminalWidget* target,
                    ghostty_action_split_direction_e direction);
  // Closes without a question. The tab closes with its last terminal.
  void closeTerminal(TerminalWidget* terminal);
  // Puts a closed split back.
  void reopenTerminal(TerminalWidget* terminal, const SplitTree::Place& place);
  [[nodiscard]] static TerminalTab* tabOf(const QWidget* widget);
  // Which terminals get the keyboard input of a terminal in this tab.
  enum class InputScope : std::uint8_t {
    Terminal,
    Tab,
    // All tabs of the window with this scope.
    Window,
  };
  [[nodiscard]] InputScope inputScope() const { return m_inputScope; }
  // Only for the TabSet. The scope of one tab can change the other tabs, so
  // use TabSet::setInputScope.
  void setInputScope(InputScope scope);
  // The tabs that contain this one, or null.
  [[nodiscard]] TabSet* tabSet() const;
  void setTabSet(TabSet* tabs);

  // Handles the split actions.
  std::optional<bool> handleAction(TerminalWidget* source,
                                   const ghostty_action_s& action);
  void applyConfig(ghostty_config_t config);

 signals:
  void titleChanged(const QString& title);
  // The color, the output alert or the command status.
  void markChanged();
  // The last terminal closed, after a question if a process ran.
  void closeRequested(TerminalTab* tab);
  void configChanged(ghostty_config_t config);
  void emptied(TerminalTab* tab);
  void newTabRequested(TerminalWidget* terminal);
  void newWindowRequested(TerminalWidget* terminal);
  // Only for the active terminal.
  void workingDirectoryChanged(const QString& directory);

 protected:
  void hideEvent(QHideEvent* event) override;
  void showEvent(QShowEvent* event) override;

 private:
  // Looks for output and commands in the terminals while another tab is shown.
  void setBackground(bool background);
  void updateCommandStatus();
  // The function puts the first panes into the tree.
  TerminalTab(GhosttyApp* app,
              QWidget* parent,
              const std::function<void(SplitTree&)>& fill);

  void schedulePlaceUpdate();
  // Applies the color rules and the title format.
  void updatePlace();
  void connectTerminal(TerminalWidget* terminal);
  void placeTerminal(TerminalWidget* terminal,
                     TerminalWidget* target,
                     ghostty_action_split_direction_e direction);
  SplitTree::Place releaseTerminal(TerminalWidget* terminal);
  bool focusSplit(ghostty_action_goto_split_e direction);
  bool resizeSplit(const ghostty_action_resize_split_s& resize);
  void toggleZoom();
  void startDrag(TerminalWidget* terminal);
  void setActive(TerminalWidget* terminal);
  void keepZoomForNavigation();
  void updateSplitState();

  GhosttyApp* m_app;
  // The leaves are SplitPanes.
  SplitTree m_splits;
  TerminalWidget* m_active = nullptr;
  QString m_titleOverride;
  // From the format for titles, or empty.
  QString m_formattedTitle;
  qhostty::TabColorRole m_colorRole = qhostty::TabColorRole::None;
  qhostty::TabColorRole m_ruleColorRole = qhostty::TabColorRole::None;
  QTimer* m_placeTimer;
  int m_placeChecks = 0;
  QPointer<TabSet> m_tabSet;
  InputScope m_inputScope = InputScope::Terminal;
  bool m_outputAlert = false;
  qhostty::CommandStatus m_commandStatus = qhostty::CommandStatus::None;
  QString m_statusText;
};
