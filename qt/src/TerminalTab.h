#pragma once

#include <QJsonObject>
#include <QWidget>

#include <optional>

#include <ghostty_ext.h>

class GhosttyApp;
class QBoxLayout;
class QSplitter;
class TerminalWidget;

class TerminalTab final : public QWidget {
  Q_OBJECT

 public:
  explicit TerminalTab(GhosttyApp* app,
                       QWidget* parent = nullptr,
                       const ghostty_surface_config_s* baseConfig = nullptr);
  // Moves the terminal from its tab to a new tab. Returns null for the only
  // terminal of a tab.
  static TerminalTab* moveToNewTab(GhosttyApp* app,
                                   TerminalWidget* terminal,
                                   QWidget* parent);

  // The splits with their folders, title and color, for the next session.
  [[nodiscard]] QJsonObject saveState() const;
  static TerminalTab* restore(GhosttyApp* app,
                              QWidget* parent,
                              const QJsonObject& state);

  [[nodiscard]] TerminalWidget* activeTerminal() const { return m_active; }
  [[nodiscard]] QList<TerminalWidget*> terminals() const;
  [[nodiscard]] QString title() const;
  void setTitleOverride(const QString& title);
  // The color scheme role that marks the tab in the tab bar, see
  // TabColors.h. Empty means none.
  [[nodiscard]] QString colorRole() const { return m_colorRole; }
  void setColorRole(const QString& role);
  [[nodiscard]] bool outputAlert() const { return m_outputAlert; }
  void setOutputAlert(bool alert);
  bool present(TerminalWidget* terminal);

  TerminalWidget* newSplit(TerminalWidget* source,
                           ghostty_action_split_direction_e direction);
  bool closeSurface(TerminalWidget* surface);
  bool moveTerminal(TerminalWidget* terminal,
                    TerminalWidget* target,
                    ghostty_action_split_direction_e direction);
  static TerminalTab* tabOf(const QWidget* widget);
  // Handles the split actions.
  std::optional<bool> handleAction(TerminalWidget* source,
                                   const ghostty_action_s& action);
  // The tab that a goto_tab action selects, or -1.
  [[nodiscard]] static int targetIndex(int value, int current, int count);
  bool focusSplit(ghostty_action_goto_split_e direction);
  bool resizeSplit(const ghostty_action_resize_split_s& resize);
  void equalizeSplits();
  void toggleZoom();
  bool canClose() const;
  void applyConfig(ghostty_config_t config);

 signals:
  void titleChanged(const QString& title);
  void colorRoleChanged(const QString& role);
  void outputAlertChanged(bool alert);
  void closeRequested(TerminalTab* tab);
  void configChanged(ghostty_config_t config);
  void emptied(TerminalTab* tab);
  void newTabRequested(TerminalWidget* terminal);
  // Only for the active terminal.
  void workingDirectoryChanged(const QString& directory);

 private:
  // The content is a terminal or a splitter with terminals.
  TerminalTab(GhosttyApp* app, QWidget* parent, QWidget* content);

  void connectTerminal(TerminalWidget* terminal);
  void placeTerminal(TerminalWidget* terminal,
                     TerminalWidget* target,
                     ghostty_action_split_direction_e direction);
  void releaseTerminal(TerminalWidget* terminal);
  void startDrag(TerminalWidget* terminal);
  void setActive(TerminalWidget* terminal);
  void collapseSplitter(QSplitter* splitter);
  void equalizeSplitter(QSplitter* splitter);
  void updateZoomVisibility();
  void keepZoomForNavigation();
  void updateSplitState();

  GhosttyApp* m_app;
  QBoxLayout* m_layout;
  TerminalWidget* m_active = nullptr;
  QString m_titleOverride;
  QString m_colorRole;
  bool m_outputAlert = false;
  bool m_zoomed = false;
};
