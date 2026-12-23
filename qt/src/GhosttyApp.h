#pragma once

#include "Notifications.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QStringList>

#include <atomic>

#include <ghostty_ext.h>

class GlobalShortcuts;
class LauncherProgress;
class MainWindow;
class QDialog;
class QMediaPlayer;
class QMessageBox;
class QTimer;
class SleepInhibitor;
class TerminalWidget;
namespace qhostty {
class SettingsWindow;
}

class GhosttyApp final : public QObject {
  Q_OBJECT

 public:
  enum class Mode {
    Standalone,
    // The terminals are in a window of another application, which keeps its
    // own color scheme, shortcuts and lifetime.
    Embedded,
  };

  explicit GhosttyApp(QObject* parent = nullptr, Mode mode = Mode::Standalone);
  ~GhosttyApp() override;

  [[nodiscard]] bool isEmbedded() const { return m_mode == Mode::Embedded; }
  bool initialize();
  bool reloadConfig(bool soft = false);
  bool reloadConfig(TerminalWidget* widget, bool soft = false);

  [[nodiscard]] ghostty_app_t handle() const { return m_app; }
  [[nodiscard]] ghostty_config_t config() const { return m_config; }

  void openConfigInWindow(const QString& path);
  void playSound(const QString& path, double volume);
  void showConfigErrors(ghostty_config_t config);
  void showConfigErrorDialog(const QStringList& messages);
  void showReloadNotification(ghostty_config_t config);
  bool toggleBackgroundOpacity();
  void applyBackgroundOpacity(TerminalWidget* widget);
  MainWindow* createWindow(
      const ghostty_surface_config_s* baseConfig = nullptr);
  MainWindow* activate(const QStringList& arguments,
                       const QString& workingDirectory);
  // The first window of the process: the windows of the last session, or a
  // new window.
  MainWindow* openFirstWindow();
  // Saves the windows if window-save-state wants it. Call it before a
  // window closes.
  void saveSession(const MainWindow* closing);
  void toggleQuickTerminal();
  // Ghostty has no option for this, so it is not in the Ghostty config.
  [[nodiscard]] static bool lastUsedTabOrder();
  static void setLastUsedTabOrder(bool enabled);
  void showSettings();
  // Qhostty's own option, because Ghostty has none: the terminal colors
  // follow the color scheme of the desktop.
  [[nodiscard]] bool usesDesktopColors() const;
  void setUsesDesktopColors(bool enabled);
  // Call when a widget gets a new palette.
  void paletteChanged();
  // Opens a tab in the last window, or a new window.
  MainWindow* openTab(ghostty_surface_config_s config);
  // True after set_window_theme with a theme other than "config".
  [[nodiscard]] bool overridesWindowTheme() const {
    return m_windowTheme != GHOSTTY_ACTION_WINDOW_THEME_CONFIG;
  }
  bool performBindingAction(const QString& action);
  void sendNotification(Notifications::Event event,
                        TerminalWidget* source,
                        const QString& title,
                        const QString& body);
  [[nodiscard]] Notifications* notifications() const {
    return m_notifications;
  }
  [[nodiscard]] LauncherProgress* launcherProgress() const {
    return m_launcherProgress;
  }
  [[nodiscard]] const QList<MainWindow*>& windows() const {
    return m_windows;
  }
  // The window for a new tab, or null. Never the quick terminal.
  [[nodiscard]] MainWindow* windowForNewTab() const;
  // Asks before it connects. Returns null for an invalid link, or if a
  // question is already open.
  QDialog* openSshLink(const QString& link);
  [[nodiscard]] SleepInhibitor* sleepInhibitor() const {
    return m_sleepInhibitor;
  }
  void registerWindow(MainWindow* window);
  void unregisterWindow(MainWindow* window);
  void registerSurface(TerminalWidget* widget);
  void unregisterSurface(TerminalWidget* widget);
  [[nodiscard]] bool hasSurface(TerminalWidget* widget) const {
    return m_surfaces.contains(widget);
  }

 private:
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
  void scheduleQuitTimer();
  void tick();
  void syncColorScheme();
  void applyWindowTheme();
  // The set_window_theme override for this session. "config" means no
  // override: window-theme applies.
  ghostty_action_window_theme_e m_windowTheme =
      GHOSTTY_ACTION_WINDOW_THEME_CONFIG;
  void syncBackgroundOpacity();
  bool applyConfigFiles();
  void updateDesktopColors();
  [[nodiscard]] QSettings openSettings() const;
  static void runStandalone(const QStringList& arguments,
                            const QString& directory = {});

  static TerminalWidget* widgetForTarget(ghostty_target_s target);

  const Mode m_mode;
  ghostty_config_t m_config = nullptr;
  ghostty_app_t m_app = nullptr;
  GlobalShortcuts* m_globalShortcuts = nullptr;
  QTimer* m_quitTimer = nullptr;
  QTimer* m_paletteTimer = nullptr;
  uint64_t m_quitDelayRemainingNs = 0;
  uint64_t m_quitTimerChunkNs = 0;
  void saveAllWindows();
  bool m_firstWindowOpened = false;
  // The number of saved windows, while they close one by one.
  qsizetype m_savedWindows = 0;
  bool m_quitting = false;
  QList<MainWindow*> m_windows;
  QPointer<MainWindow> m_quickTerminal;
  QSet<TerminalWidget*> m_surfaces;
  Notifications* m_notifications;
  LauncherProgress* m_launcherProgress;
  SleepInhibitor* m_sleepInhibitor;
  QByteArray m_desktopColors;
  QPointer<QMessageBox> m_sshQuestion;
  QPointer<qhostty::SettingsWindow> m_settings;
  std::atomic_bool m_tickQueued = false;
  bool m_backgroundOpaque = false;
  QMediaPlayer* m_soundPlayer = nullptr;
  QPointer<QMessageBox> m_configErrors;
  ghostty_config_t m_opaqueConfig = nullptr;
};
