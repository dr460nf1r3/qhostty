#pragma once

#include "OwnConfig.h"

#include <QByteArrayView>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QSize>
#include <QString>

#include <ghostty_ext.h>

#include <cstdint>
#include <optional>

class CommandPalette;
class GhosttyApp;
class QCloseEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QMenu;
class QShowEvent;
class QStackedWidget;
class QVBoxLayout;
class RecentTabSwitcher;
class TabBar;
class TabOverview;
class TerminalTab;
class TerminalWidget;
class Toast;

class MainWindow final : public QMainWindow {
  Q_OBJECT

 public:
  enum class Role : std::uint8_t {
    Normal,
    QuickTerminal,
  };

  explicit MainWindow(GhosttyApp* app,
                      QWidget* parent = nullptr,
                      const ghostty_surface_config_s* baseConfig = nullptr,
                      bool createInitialTab = true,
                      Role role = Role::Normal,
                      qhostty::OwnConfigPointer ownConfig = nullptr);
  ~MainWindow() override;

  // Without options of its own, the tab has those of the window.
  int addTab(const ghostty_surface_config_s* baseConfig = nullptr,
             const qhostty::OwnConfigPointer& ownConfig = nullptr);
  // Without an index, window-new-tab-position decides.
  int adoptTab(TerminalTab* tab,
               const QString& title,
               std::optional<int> position = std::nullopt);
  // Closes the tab without a question.
  void removeTab(TerminalTab* tab);
  // A tab from TerminalTab::saveLayout.
  int openTab(const QJsonObject& state);
  // Input in one terminal goes to all terminals in all tabs.
  void setInputShared(bool shared);
  [[nodiscard]] std::optional<bool> handleAction(
      TerminalWidget* source,
      const ghostty_action_s& action);
  [[nodiscard]] TerminalTab* currentTab() const;
  [[nodiscard]] QList<TerminalTab*> tabs() const;
  [[nodiscard]] bool hasRunningProcess() const;
  // The names of the running programs, as far as they are known.
  [[nodiscard]] QStringList runningPrograms() const;
  // Asks once if a process still runs. The window can be deleted during the
  // question; the result is then false.
  [[nodiscard]] bool canClose();
  [[nodiscard]] bool isQuickTerminal() const {
    return m_role == Role::QuickTerminal;
  }
  void setQuickTerminalAutohide(bool enabled) {
    m_quickTerminalAutohide = enabled;
  }
  void applyConfig(ghostty_config_t config);
  // The configuration of the app, or the one with the options of this window.
  [[nodiscard]] ghostty_config_t config() const;
  // The size, state and tabs, for the next session.
  [[nodiscard]] QJsonObject saveState() const;
  void restoreState(const QJsonObject& state);
  [[nodiscard]] static bool hasTabs(const QJsonObject& state);
  void showToast(const QString& message);
  // Returns the window that holds the tab, or nullptr.
  [[nodiscard]] static MainWindow* ownerOf(const TerminalTab* tab);
  void closeConfirmed();
  // The first call sets the size that reset_window_size restores.
  void applyInitialSize(const QSize& size);
  void setTitleOverride(const QString& title);

 protected:
  void changeEvent(QEvent* event) override;
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dragMoveEvent(QDragMoveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  enum class CloseState : std::uint8_t {
    // Closing hides the quick terminal, and asks in other windows.
    Default,
    // The last tab is gone.
    Empty,
    // The user already agreed.
    Confirmed,
  };

  struct TakenTab {
    TerminalTab* tab = nullptr;
    QString title;
  };

  // Asks first if a process still runs.
  void closeTab(int index);
  void closeTabs(ghostty_action_close_tab_mode_e mode, TerminalTab* source);
  void detachTab(int index, std::optional<QPoint> position = std::nullopt);
  // The new window has the size of this one.
  MainWindow* openInNewWindow(TerminalTab* tab, const QString& title);
  TakenTab takeTab(int index);
  // Keeps the tabs for undo. False if they stay in the window.
  bool keepTabs();
  void closeIfEmpty();
  void startTabDrag(int index);
  void showTabMenu(const QPoint& position);
  // The tab bar and the New Tab button.
  [[nodiscard]] QWidget* createTabRow();
  void connectTab(TerminalTab* tab);
  void addTabColorMenu(QMenu* menu, TerminalTab* tab);
  void updateTabColor(TerminalTab* tab);
  void updateTabTitle(TerminalTab* tab, const QString& title);
  void updateWindowTitle();
  void applyBackgroundBlur();
  // For gtk-titlebar-hide-when-maximized.
  void updateTitleBar();
  void applyStartupState(ghostty_config_t config);
  bool resizeTerminal(TerminalTab* tab,
                      TerminalWidget* terminal,
                      const ghostty_action_resize_window_s& size);
  void openInheritedTab(TerminalWidget* source);
  void changeWindowFlag(Qt::WindowType flag, bool enabled);
  void promptTitle(ghostty_action_prompt_title_e kind,
                   TerminalTab* tab,
                   TerminalWidget* source);
  void focusCurrentTerminal();
  // Also true if a dialog or a menu of the window has the focus.
  [[nodiscard]] bool ownsFocus() const;
  // For quick-terminal-autohide.
  void hideOnFocusLoss();
  bool selectTab(int value);
  void toggleTabOverview();
  void toggleCommandPalette(TerminalWidget* source);

  GhosttyApp* m_app;
  // The options of this window only, or null.
  qhostty::OwnConfigPointer m_ownConfig;
  TabBar* m_tabBar;
  QStackedWidget* m_stack;
  RecentTabSwitcher* m_recentTabs;
  QVBoxLayout* m_layout = nullptr;
  QWidget* m_tabRow;
  Toast* m_toast = nullptr;
  Role m_role;
  CloseState m_closeState = CloseState::Default;
  QPointer<CommandPalette> m_commandPalette;
  QPointer<TabOverview> m_tabOverview;
  QString m_titleOverride;
  std::optional<QSize> m_initialSize = std::nullopt;
  bool m_quickTerminalAutohide = false;
  bool m_backgroundBlur = false;
  bool m_hidesMaximizedTitleBar = false;
  bool m_newTabAtEnd = false;
  bool m_inputShared = false;
};
