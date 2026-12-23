#pragma once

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
class EmbeddedTabs final : public QTabWidget {
  Q_OBJECT

 public:
  explicit EmbeddedTabs(std::shared_ptr<GhosttyApp> app,
                        QWidget* parent = nullptr);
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
  void lastTabClosed();

 private:
  void addTerminalTab(TerminalTab* tab);
  void openTab(const ghostty_surface_config_s& config);
  // Asks first if a process still runs.
  void closeTerminalTab(TerminalTab* tab);
  void removeTerminalTab(TerminalTab* tab);
  void closeIfEmpty();
  void setTitle(TerminalTab* tab, const QString& title);
  [[nodiscard]] bool hasFocusInside() const;
  void updateFocusProxy();
  [[nodiscard]] TerminalWidget* currentTerminal() const;

  std::shared_ptr<GhosttyApp> m_app;
  PanelBackground* m_background;
  QList<QPointer<QAction>> m_hostActions;
};
