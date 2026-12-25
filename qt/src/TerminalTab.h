#pragma once

#include "OwnConfig.h"

#include "TabColors.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <cstdint>
#include <optional>

#include <ghostty_ext.h>

class GhosttyApp;
class QBoxLayout;
class QSplitter;
class QTimer;
class TerminalWidget;
struct SplitPlace;

class TerminalTab final : public QWidget {
  Q_OBJECT

 public:
  explicit TerminalTab(GhosttyApp* app,
                       QWidget* parent = nullptr,
                       const ghostty_surface_config_s* baseConfig = nullptr,
                       const qhostty::OwnConfigPointer& ownConfig = nullptr);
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
  bool present(TerminalWidget* terminal);

  // The new terminal inherits from the source what the start does not set.
  TerminalWidget* newSplit(TerminalWidget* source,
                           ghostty_action_split_direction_e direction,
                           const ghostty_surface_config_s* start = nullptr,
                           qhostty::OwnConfigPointer ownConfig = nullptr);
  bool moveTerminal(TerminalWidget* terminal,
                    TerminalWidget* target,
                    ghostty_action_split_direction_e direction);
  // Closes without a question. The tab closes with its last terminal.
  void closeTerminal(TerminalWidget* terminal);
  // Puts a closed split back.
  void reopenTerminal(TerminalWidget* terminal, const SplitPlace& place);
  [[nodiscard]] static TerminalTab* tabOf(const QWidget* widget);
  // Which terminals get the keyboard input of a terminal in this tab.
  enum class InputScope : std::uint8_t {
    Terminal,
    Tab,
    // All tabs of the window with this scope.
    Window,
  };
  [[nodiscard]] InputScope inputScope() const { return m_inputScope; }
  void setInputScope(InputScope scope);
  // The other terminals that get the input of the terminal.
  [[nodiscard]] QList<TerminalWidget*> inputPeers(
      const TerminalWidget* terminal) const;

  // Handles the split actions.
  std::optional<bool> handleAction(TerminalWidget* source,
                                   const ghostty_action_s& action);
  // The tab that a goto_tab action selects, or -1.
  [[nodiscard]] static int targetIndex(int value, int current, int count);
  // The new index for a move_tab action, which wraps around.
  [[nodiscard]] static int movedIndex(int index, int amount, int count);
  // Asks if a process still runs. The tab can be deleted during the question;
  // the result is then false.
  [[nodiscard]] bool canClose();
  [[nodiscard]] bool hasRunningProcess() const;
  // The names of the running programs, as far as they are known.
  [[nodiscard]] QStringList runningPrograms() const;
  void applyConfig(ghostty_config_t config);

 signals:
  void titleChanged(const QString& title);
  void colorRoleChanged(qhostty::TabColorRole role);
  void outputAlertChanged(bool alert);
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
  // Looks for output in the terminals while another tab is shown.
  void setBackground(bool background);
  // The content is a SplitPane or a splitter with panes.
  TerminalTab(GhosttyApp* app, QWidget* parent, QWidget* content);

  void schedulePlaceUpdate();
  // Applies the color rules and the title format.
  void updatePlace();
  void connectTerminal(TerminalWidget* terminal);
  void placeTerminal(TerminalWidget* terminal,
                     TerminalWidget* target,
                     ghostty_action_split_direction_e direction);
  void releaseTerminal(TerminalWidget* terminal);
  [[nodiscard]] SplitPlace placeOf(TerminalWidget* terminal);
  bool focusSplit(ghostty_action_goto_split_e direction);
  bool resizeSplit(const ghostty_action_resize_split_s& resize);
  void equalizeSplits();
  void toggleZoom();
  void endZoom();
  void startDrag(TerminalWidget* terminal);
  void setActive(TerminalWidget* terminal);
  void collapseSplitter(QSplitter* splitter);
  // Replaces a direct child of this tab or of a splitter.
  void replaceContent(QWidget* current, QWidget* replacement);
  void updateZoomVisibility();
  void keepZoomForNavigation();
  void updateSplitState();

  GhosttyApp* m_app;
  QBoxLayout* m_layout;
  TerminalWidget* m_active = nullptr;
  QString m_titleOverride;
  // From the format for titles, or empty.
  QString m_formattedTitle;
  qhostty::TabColorRole m_colorRole = qhostty::TabColorRole::None;
  qhostty::TabColorRole m_ruleColorRole = qhostty::TabColorRole::None;
  QTimer* m_placeTimer;
  InputScope m_inputScope = InputScope::Terminal;
  bool m_outputAlert = false;
  bool m_zoomed = false;
};
