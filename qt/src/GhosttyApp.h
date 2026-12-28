#pragma once

#include "GhosttyConfig.h"
#include "Notifications.h"
#include "SessionManager.h"
#include "TabTitle.h"
#include "TerminalStart.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QStringList>

#include <ghostty_ext.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>

class ActivityTracker;
class ClosedItems;
class ConfigErrorDialog;
class GlobalShortcuts;
class LauncherProgress;
class MainWindow;
class QDialog;
class QMediaPlayer;
class QMessageBox;
class QDialog;
class QTimer;
class QuitTimer;
class SleepInhibitor;
class TerminalWidget;
namespace qhostty {
enum class CloseScope : quint8;
class SettingsWindow;
class TabColorRules;
}  // namespace qhostty

class GhosttyApp final : public QObject {
  Q_OBJECT

 public:
  enum class Mode : std::uint8_t {
    Standalone,
    // The terminals are in a window of another application, which keeps its
    // own color scheme, shortcuts and lifetime.
    Embedded,
  };

  explicit GhosttyApp(QObject* parent = nullptr, Mode mode = Mode::Standalone);
  ~GhosttyApp() override;

  [[nodiscard]] bool isEmbedded() const { return m_mode == Mode::Embedded; }
  bool initialize();
  bool reloadConfig();
  using TerminalList = std::function<QList<TerminalWidget*>()>;
  // Asks once if a process still runs in the terminals. Asks again if other
  // terminals with a process came during the question. False if the user keeps
  // them, or if the parent is gone.
  [[nodiscard]] bool confirmClose(QWidget* parent,
                                  qhostty::CloseScope scope,
                                  const TerminalList& terminals);
  // The question of confirmClose, always. The user can turn it off.
  [[nodiscard]] bool askToClose(QWidget* parent,
                                qhostty::CloseScope scope,
                                const QStringList& programs);
  void showAbout(QWidget* parent);
  void checkForUpdates(QWidget* parent);

  [[nodiscard]] ghostty_app_t handle() const { return m_app; }
  [[nodiscard]] ghostty_config_t config() const { return m_config.handle(); }

  void playSound(const QString& path, double volume);
  // For new surfaces, while toggle_background_opacity is active.
  void applyBackgroundOpacity(TerminalWidget* widget);
  MainWindow* createWindow(const qhostty::TerminalStart& start = {});
  // Null if there are no options.
  [[nodiscard]] qhostty::OwnConfigPointer loadOwnConfig(
      const qhostty::ConfigOptions& options);
  [[nodiscard]] ghostty_config_t configFor(
      const qhostty::OwnConfigPointer& ownConfig) const {
    return ownConfig != nullptr ? ownConfig->handle() : config();
  }
  // See LaunchRequest. Returns the window with the new terminal, if any.
  MainWindow* activate(const QStringList& arguments,
                       const QString& workingDirectory);
  // The first window of the process: the windows of the last session, or a
  // new window.
  MainWindow* openFirstWindow();
  // Call before a window closes.
  void saveSession(const MainWindow* closing);
  void toggleQuickTerminal();
  // Switches that Ghostty has no option for, so they are not in its config.
  enum class Preference : std::uint8_t {
    // Ctrl+Tab goes to the tab that the user used last.
    LastUsedTabOrder,
    // Each split has a bar with its title and buttons.
    SplitHeaders,
    // Background tabs show if their command runs, succeeded or failed.
    CommandStatus,
    // Terminals show the container that they run in.
    ContainerMarks,
    Count,
  };
  [[nodiscard]] bool isEnabled(Preference preference) const;
  void setEnabled(Preference preference, bool enabled);
  void showSettings();
  // Qhostty's own option, because Ghostty has none: the terminal colors
  // follow the color scheme of the desktop.
  [[nodiscard]] bool usesDesktopColors() const;
  void setUsesDesktopColors(bool enabled);
  // The fixed-width font of the desktop, if the user sets no font-family.
  [[nodiscard]] bool usesDesktopFont() const;
  void setUsesDesktopFont(bool enabled);
  // Call when a widget gets a new palette.
  void paletteChanged();
  // The terminal with this GHOSTTY_SURFACE_ID, or null. Without an ID, the
  // active terminal of the last window.
  [[nodiscard]] TerminalWidget* terminalForNewSplit(quint64 surfaceId) const;
  // Opens a tab in the last window, or a new window.
  MainWindow* openTab(qhostty::TerminalStart start);
  // True after set_window_theme with a theme other than "config".
  [[nodiscard]] bool overridesWindowTheme() const {
    return m_windowTheme != GHOSTTY_ACTION_WINDOW_THEME_CONFIG;
  }
  bool performBindingAction(const QString& action);
  void sendNotification(Notifications::Event event,
                        TerminalWidget* source,
                        const QString& title,
                        const QString& body);
  [[nodiscard]] Notifications* notifications() const { return m_notifications; }
  [[nodiscard]] LauncherProgress* launcherProgress() const {
    return m_launcherProgress;
  }
  [[nodiscard]] const QList<MainWindow*>& windows() const { return m_windows; }
  // The window for a new tab, or null. Never the quick terminal.
  [[nodiscard]] MainWindow* windowForNewTab() const;
  // Asks before it connects. Returns null for an invalid link, or if a
  // question is already open.
  QDialog* openSshLink(const QString& link);
  [[nodiscard]] SleepInhibitor* sleepInhibitor() const {
    return m_sleepInhibitor;
  }
  [[nodiscard]] ClosedItems* closedItems() const { return m_closedItems; }
  // Whether the application ends when this window closes.
  [[nodiscard]] bool endsWithout(const MainWindow* window) const;
  [[nodiscard]] ActivityTracker* activities() const { return m_activities; }
  [[nodiscard]] qhostty::TabColorRules* tabColorRules() const {
    return m_tabColorRules;
  }
  void editTabColorRules(QWidget* parent);
  [[nodiscard]] const qhostty::TabTitleFormat& tabTitleFormat() const {
    return m_tabTitleFormat;
  }
  // False if the settings cannot be written.
  bool setTabTitleFormat(const qhostty::TabTitleFormat& format);
  void editTabTitles(QWidget* parent);
  // The patterns of the text picker.
  void editTextPatterns(QWidget* parent);
  void registerWindow(MainWindow* window);
  void unregisterWindow(MainWindow* window);
  void registerSurface(TerminalWidget* widget);
  void unregisterSurface(TerminalWidget* widget);
  [[nodiscard]] bool hasSurface(TerminalWidget* widget) const {
    return m_surfaces.contains(widget);
  }

 signals:
  void preferenceChanged(GhosttyApp::Preference preference);
  void tabTitleFormatChanged();

 private slots:
  // The font or the cursor of the desktop can be different now.
  void desktopStyleChanged();

 private:
  // Shows the dialog, and the failure if save() returns false afterwards.
  void openEditor(QDialog* dialog,
                  const std::function<bool()>& save,
                  const QString& failure);
  static void wakeupCallback(void* userdata);
  static bool actionCallback(ghostty_app_t app,
                             ghostty_target_s target,
                             ghostty_action_s action);
  static ghostty_clipboard_read_result_e readClipboardCallback(
      void* userdata,
      ghostty_clipboard_e location,
      void* state,
      const char* const* mimes,
      size_t mimeCount,
      bool list);
  static void confirmReadClipboardCallback(
      void* userdata,
      const ghostty_clipboard_confirm_s* confirm,
      void* state,
      ghostty_clipboard_request_e request);
  static void writeClipboardCallback(
      void* userdata,
      ghostty_clipboard_e location,
      const ghostty_clipboard_content_s* contents,
      size_t count,
      bool confirm);
  static void closeSurfaceCallback(void* userdata, bool processAlive);

  bool handleAction(ghostty_target_s target, ghostty_action_s action);
  void scheduleTick();
  void tick();
  void syncColorScheme();
  void applyWindowTheme();
  bool toggleBackgroundOpacity();
  // The app gives its configuration to all surfaces. Call this afterwards for
  // those that need another one.
  void updateSurfaceConfigs();
  // The configuration of the terminal: opaque if the user toggled it.
  [[nodiscard]] ghostty_config_t surfaceConfig(
      const TerminalWidget* widget) const;
  // Loads the options of windows and terminals again.
  void reloadOwnConfigs();
  // Soft reloads only update the conditional options, such as light and dark
  // themes. A null widget means all.
  bool handleReload(TerminalWidget* widget, bool soft);
  // Loads the files again. Null on failure.
  [[nodiscard]] GhosttyConfig loadConfig();
  bool applyConfigFiles();
  void configChanged(ghostty_config_t config);
  void showConfigErrors(const QStringList& messages);
  void showReloadNotification(ghostty_config_t config);
  bool openConfig(ghostty_action_open_config_e mode);
  void openConfigInWindow(const QString& path);
  bool closeAllWindows();
  bool goToWindow(MainWindow* current, ghostty_action_goto_window_e direction);
  void toggleVisibility();
  void startQuitTimer();
  void saveAllWindows();
  [[nodiscard]] qhostty::DesktopConfig readDesktopConfig() const;
  void updateDesktopConfig();
  [[nodiscard]] GhosttyConfig loadOpaqueConfig() const;
  [[nodiscard]] QSettings openSettings() const;
  static void runStandalone(const QStringList& arguments,
                            const QString& directory = {});

  static TerminalWidget* widgetForTarget(ghostty_target_s target);

  const Mode m_mode;
  GhosttyConfig m_config;
  // Only while the user toggled the background to opaque.
  GhosttyConfig m_opaqueConfig;
  QList<std::weak_ptr<qhostty::OwnConfig>> m_ownConfigs;
  ghostty_app_t m_app = nullptr;
  // The set_window_theme override for this session. "config" means no
  // override: window-theme applies.
  ghostty_action_window_theme_e m_windowTheme =
      GHOSTTY_ACTION_WINDOW_THEME_CONFIG;
  qhostty::DesktopConfig m_desktopConfig;
  std::array<bool, static_cast<size_t>(Preference::Count)> m_preferences = {};
  SessionManager m_session;
  QList<MainWindow*> m_windows;
  QSet<TerminalWidget*> m_surfaces;
  std::atomic_bool m_tickQueued = false;
  QuitTimer* m_quitTimer;
  QTimer* m_paletteTimer;
  QTimer* m_freeMemoryTimer;
  Notifications* m_notifications;
  LauncherProgress* m_launcherProgress;
  SleepInhibitor* m_sleepInhibitor;
  ActivityTracker* m_activities;
  ClosedItems* m_closedItems;
  qhostty::TabColorRules* m_tabColorRules;
  qhostty::TabTitleFormat m_tabTitleFormat;
  GlobalShortcuts* m_globalShortcuts = nullptr;
  QMediaPlayer* m_soundPlayer = nullptr;
  QPointer<MainWindow> m_quickTerminal;
  QPointer<qhostty::SettingsWindow> m_settings;
  QPointer<ConfigErrorDialog> m_configErrors;
  QPointer<QMessageBox> m_sshQuestion;
};
