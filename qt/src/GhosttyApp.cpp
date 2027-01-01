#include "GhosttyApp.h"

#include "AboutDialog.h"
#include "ActivityTracker.h"
#include "CgroupScope.h"
#include "ClipboardBridge.h"
#include "CloseQuestion.h"
#include "ClosedItems.h"
#include "ConfigErrorDialog.h"
#include "ConfigReader.h"
#include "DesktopColors.h"
#include "DropText.h"
#include "EmbeddedTabs.h"
#include "GlobalShortcuts.h"
#include "LaunchRequest.h"
#include "LauncherProgress.h"
#include "MainWindow.h"
#include "Notifications.h"
#include "Presets.h"
#include "ProgramStatus.h"
#include "QuickTerminal.h"
#include "QuitTimer.h"
#include "SleepInhibitor.h"
#include "SshLink.h"
#include "TabColorRules.h"
#include "TabColorRulesDialog.h"
#include "TabTitleDialog.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TextPatternsDialog.h"
#include "UpdateCheck.h"
#include "settings/ConfigStore.h"
#include "settings/SettingsWindow.h"

#include <QApplication>
#include <QMessageBox>
#ifdef QHOSTTY_HAS_MULTIMEDIA
#include <QAudioOutput>
#include <QMediaPlayer>
#endif
#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QInputMethod>
#include <QMetaObject>
#include <QPalette>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStyleHints>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <utility>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {
const QString desktopColorsKey = QStringLiteral("ColorsFromDesktop");
const QString desktopFontKey = QStringLiteral("FontFromDesktop");

struct PreferenceSetting {
  const char* key;
  bool isDefault;
};

// In the order of GhosttyApp::Preference.
constexpr std::array preferenceSettings{
    PreferenceSetting{"LastUsedTabOrder", false},
    PreferenceSetting{"SplitHeaders", false},
    PreferenceSetting{"CommandStatus", true},
    PreferenceSetting{"ContainerMarks", true},
};
static_assert(preferenceSettings.size() ==
              static_cast<size_t>(GhosttyApp::Preference::Count));

constexpr auto desktopStyleDelay = std::chrono::milliseconds(200);
// The windows and tabs that close together must be gone.
constexpr auto freeMemoryDelay = std::chrono::seconds(2);

// The bits of app-notifications.
constexpr unsigned configReloadNotification = 1U << 1U;

void logDiagnostics(const QStringList& messages) {
  for (const QString& message : messages) {
    qWarning().noquote() << "Ghostty config:" << message;
  }
}

void showWindow(QWidget* window) {
  window->show();
  window->raise();
  window->activateWindow();
}
}  // namespace

GhosttyApp::GhosttyApp(QObject* parent, Mode mode)
    : QObject(parent),
      m_mode(mode),
      m_quitTimer(new QuitTimer(this)),
      m_paletteTimer(new QTimer(this)),
      m_freeMemoryTimer(new QTimer(this)),
      m_notifications(new Notifications(this)),
      m_launcherProgress(new LauncherProgress(mode == Mode::Standalone, this)),
      m_sleepInhibitor(new SleepInhibitor(this)),
      m_activities(new ActivityTracker(this)),
      m_closedItems(new ClosedItems(this)),
      m_tabColorRules(new qhostty::TabColorRules(this)) {
  // An embedded terminal shows no tab colors.
  if (!isEmbedded()) {
    m_tabColorRules->load();
  }
  QSettings settings = openSettings();
  m_tabTitleFormat = qhostty::TabTitleFormat::load(settings);
  for (size_t index = 0; index < preferenceSettings.size(); ++index) {
    const PreferenceSetting& setting = preferenceSettings.at(index);
    m_preferences.at(index) =
        settings.value(QLatin1StringView(setting.key), setting.isDefault)
            .toBool();
  }
  m_paletteTimer->setSingleShot(true);
  connect(m_paletteTimer, &QTimer::timeout, this,
          &GhosttyApp::updateDesktopConfig);
  m_freeMemoryTimer->setSingleShot(true);
  m_freeMemoryTimer->setInterval(freeMemoryDelay);
#ifdef __GLIBC__
  // Else glibc keeps many megabytes of each closed terminal.
  connect(m_freeMemoryTimer, &QTimer::timeout, this, [] { malloc_trim(0); });
#endif
  connect(m_quitTimer, &QuitTimer::expired, qApp, &QCoreApplication::quit);
  if (qApp != nullptr && !isEmbedded()) {
    qApp->setQuitOnLastWindowClosed(false);
  }
}

GhosttyApp::~GhosttyApp() {
  while (!m_windows.isEmpty()) {
    delete *m_windows.begin();
  }
  delete m_closedItems;
  // Closed terminals can still wait for their deletion.
  while (!m_surfaces.isEmpty()) {
    delete *m_surfaces.cbegin();
  }

  if (m_app != nullptr) {
    ghostty_app_free(m_app);
    m_app = nullptr;
  }
}

bool GhosttyApp::initialize() {
  m_desktopConfig = readDesktopConfig();
  m_config = loadConfig();
  if (!m_config) {
    qCritical() << "Failed to create Ghostty configuration";
    return false;
  }

  ghostty_runtime_config_s runtime = {};
  runtime.userdata = this;
  runtime.supports_selection_clipboard =
      QGuiApplication::clipboard()->supportsSelection();
  runtime.wakeup_cb = &GhosttyApp::wakeupCallback;
  runtime.action_cb = &GhosttyApp::actionCallback;
  runtime.read_clipboard_cb = &GhosttyApp::readClipboardCallback;
  runtime.confirm_read_clipboard_cb = &GhosttyApp::confirmReadClipboardCallback;
  runtime.write_clipboard_cb = &GhosttyApp::writeClipboardCallback;
  runtime.close_surface_cb = &GhosttyApp::closeSurfaceCallback;

  m_app = ghostty_app_new(&runtime, config());
  if (m_app == nullptr) {
    qCritical() << "Failed to create Ghostty application";
    return false;
  }
  installCgroupScopeCallback(m_app);
  qhostty::installProgramStatusCallback();

  if (!isEmbedded()) {
    m_globalShortcuts = new GlobalShortcuts(this, this);
    m_globalShortcuts->refresh(config());
  }

  connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
          [this](Qt::ApplicationState state) {
            if (m_app != nullptr) {
              ghostty_app_set_focus(m_app, state == Qt::ApplicationActive);
            }
          });
  connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
          [this](Qt::ColorScheme) { syncColorScheme(); });
  connect(QGuiApplication::styleHints(), &QStyleHints::cursorFlashTimeChanged,
          this, &GhosttyApp::desktopStyleChanged);
  // Qt has no signal for a change of the fixed-width font. The Plasma platform
  // theme reads the fonts again after this one.
  QDBusConnection::sessionBus().connect(
      QString(), QStringLiteral("/KDEPlatformTheme"),
      QStringLiteral("org.kde.KDEPlatformTheme"),
      QStringLiteral("refreshFonts"), this, SLOT(desktopStyleChanged()));
  connect(QGuiApplication::inputMethod(), &QInputMethod::localeChanged, this,
          [this] {
            if (m_app != nullptr) {
              ghostty_app_keyboard_changed(m_app);
            }
          });

#if QT_CONFIG(sessionmanager)
  // X11 session managers.
  connect(qGuiApp, &QGuiApplication::commitDataRequest, this,
          &GhosttyApp::saveAllWindows, Qt::DirectConnection);
#endif

  ghostty_app_set_focus(m_app,
                        qGuiApp->applicationState() == Qt::ApplicationActive);
  applyWindowTheme();
  syncColorScheme();
  return true;
}

GhosttyConfig GhosttyApp::loadConfig() {
  GhosttyConfig loaded = GhosttyConfig::load(m_desktopConfig);
  if (loaded) {
    const QStringList messages = loaded.diagnostics();
    logDiagnostics(messages);
    showConfigErrors(messages);
  }
  return loaded;
}

bool GhosttyApp::reloadConfig() {
  return handleReload(nullptr, false);
}

bool GhosttyApp::handleReload(TerminalWidget* widget, bool soft) {
  if (m_app == nullptr || !m_config) {
    return false;
  }
  if (widget == nullptr) {
    if (soft) {
      ghostty_app_update_config(m_app, config());
      updateSurfaceConfigs();
      return true;
    }
    if (!applyConfigFiles()) {
      return false;
    }
    showReloadNotification(config());
    return true;
  }

  if (widget->surface() == nullptr) {
    return false;
  }
  if (soft) {
    ghostty_surface_update_config(widget->surface(), surfaceConfig(widget));
    return true;
  }
  if (const qhostty::OwnConfigPointer& own = widget->ownConfig()) {
    if (!own->load(m_desktopConfig, static_cast<bool>(m_opaqueConfig))) {
      return false;
    }
    showReloadNotification(own->handle());
    ghostty_surface_update_config(widget->surface(), surfaceConfig(widget));
    return true;
  }
  const GhosttyConfig replacement = loadConfig();
  if (!replacement) {
    return false;
  }
  showReloadNotification(replacement.handle());
  ghostty_surface_update_config(widget->surface(), replacement.handle());
  updateSurfaceConfigs();
  return true;
}

bool GhosttyApp::applyConfigFiles() {
  const GhosttyConfig replacement = loadConfig();
  if (!replacement) {
    return false;
  }
  reloadOwnConfigs();
  ghostty_app_update_config(m_app, replacement.handle());
  updateSurfaceConfigs();
  return true;
}

bool GhosttyApp::toggleBackgroundOpacity() {
  const double opacity =
      qhostty::configValue<double>(config(), "background-opacity").value_or(1);
  if (opacity >= 1 && !m_opaqueConfig) {
    return false;
  }
  m_opaqueConfig = m_opaqueConfig ? GhosttyConfig() : loadOpaqueConfig();
  reloadOwnConfigs();
  for (const TerminalWidget* widget : m_surfaces) {
    if (widget->surface() != nullptr) {
      ghostty_surface_update_config(widget->surface(), surfaceConfig(widget));
    }
  }
  return true;
}

GhosttyConfig GhosttyApp::loadOpaqueConfig() const {
  qhostty::DesktopConfig desktop = m_desktopConfig;
  desktop.overrides += "background-opacity = 1\n";
  return GhosttyConfig::load(desktop);
}

ghostty_config_t GhosttyApp::surfaceConfig(const TerminalWidget* widget) const {
  if (const qhostty::OwnConfigPointer& own = widget->ownConfig()) {
    return own->surfaceHandle();
  }
  return m_opaqueConfig ? m_opaqueConfig.handle() : config();
}

void GhosttyApp::updateSurfaceConfigs() {
  if (m_opaqueConfig) {
    m_opaqueConfig = loadOpaqueConfig();
  }
  for (const TerminalWidget* widget : std::as_const(m_surfaces)) {
    if (widget->surface() != nullptr &&
        (m_opaqueConfig || widget->ownConfig() != nullptr)) {
      ghostty_surface_update_config(widget->surface(), surfaceConfig(widget));
    }
  }
}

void GhosttyApp::reloadOwnConfigs() {
  m_ownConfigs.removeIf([](const auto& entry) { return entry.expired(); });
  for (const auto& entry : std::as_const(m_ownConfigs)) {
    if (const qhostty::OwnConfigPointer own = entry.lock()) {
      own->load(m_desktopConfig, static_cast<bool>(m_opaqueConfig));
    }
  }
}

qhostty::OwnConfigPointer GhosttyApp::loadOwnConfig(
    const qhostty::ConfigOptions& options) {
  if (options.options.isEmpty()) {
    return nullptr;
  }
  auto own = std::make_shared<qhostty::OwnConfig>(options);
  if (!own->load(m_desktopConfig, static_cast<bool>(m_opaqueConfig))) {
    return nullptr;
  }
  m_ownConfigs.removeIf([](const auto& entry) { return entry.expired(); });
  m_ownConfigs.append(own);
  // Only the errors of the options: the others were already on the screen.
  QStringList messages = own->diagnostics();
  const QStringList known = m_config.diagnostics();
  messages.removeIf(
      [&known](const QString& message) { return known.contains(message); });
  if (!messages.isEmpty()) {
    logDiagnostics(messages);
    showConfigErrors(messages);
  }
  return own;
}

void GhosttyApp::applyBackgroundOpacity(TerminalWidget* widget) {
  if (m_opaqueConfig && widget->surface() != nullptr) {
    ghostty_surface_update_config(widget->surface(), surfaceConfig(widget));
  }
}

void GhosttyApp::showConfigErrors(const QStringList& messages) {
  if (messages.isEmpty()) {
    if (m_configErrors != nullptr) {
      m_configErrors->close();
    }
    return;
  }
  // Show the dialog after the windows that open now, so it stays on top.
  QTimer::singleShot(0, this, [this, messages] {
    if (m_configErrors == nullptr) {
      m_configErrors = new ConfigErrorDialog();
      connect(m_configErrors, &ConfigErrorDialog::reloadRequested, this,
              &GhosttyApp::reloadConfig);
    }
    m_configErrors->setMessages(messages);
    m_configErrors->show();
    m_configErrors->raise();
  });
}

void GhosttyApp::showReloadNotification(ghostty_config_t config) {
  const unsigned enabled =
      qhostty::configValue<unsigned>(config, "app-notifications")
          .value_or(configReloadNotification);
  if ((enabled & configReloadNotification) == 0) {
    return;
  }
  for (MainWindow* window : m_windows) {
    if (window->isVisible()) {
      window->showToast(tr("Reloaded the configuration"));
    }
  }
}

void GhosttyApp::playSound(const QString& path, double volume) {
#ifdef QHOSTTY_HAS_MULTIMEDIA
  if (m_soundPlayer == nullptr) {
    m_soundPlayer = new QMediaPlayer(this);
    m_soundPlayer->setAudioOutput(new QAudioOutput(m_soundPlayer));
  }
  m_soundPlayer->audioOutput()->setVolume(static_cast<float>(volume));
  m_soundPlayer->setSource(QUrl::fromLocalFile(path));
  m_soundPlayer->play();
#else
  Q_UNUSED(path);
  Q_UNUSED(volume);
  qWarning("Qhostty was built without Qt Multimedia, so bell audio is off");
#endif
}

void GhosttyApp::openConfigInWindow(const QString& path) {
  QString editor = qEnvironmentVariable("VISUAL");
  if (editor.isEmpty()) {
    editor = qEnvironmentVariable("EDITOR");
  }
  if (editor.isEmpty()) {
    editor = QStringLiteral("vi");
  }

  createWindow({.command = editor + u' ' + ghosttyShellQuote(path)});
}

MainWindow* GhosttyApp::createWindow(const qhostty::TerminalStart& start) {
  auto* window = new MainWindow(this, nullptr, start);
  window->show();
  return window;
}

MainWindow* GhosttyApp::openFirstWindow() {
  MainWindow* first = nullptr;
  const QJsonArray saved = m_session.takeSavedWindows(config());
  for (const QJsonValue& value : saved) {
    const QJsonObject state = value.toObject();
    if (!MainWindow::hasTabs(state)) {
      continue;
    }
    auto* window = new MainWindow(this, nullptr, {}, false);
    window->restoreState(state);
    window->show();
    first = first == nullptr ? window : first;
  }
  return first != nullptr ? first : createWindow();
}

void GhosttyApp::saveAllWindows() {
  m_session.save(config(), m_windows);
}

void GhosttyApp::saveSession(const MainWindow* closing) {
  m_session.windowClosing(config(), m_windows, closing);
}

void GhosttyApp::toggleQuickTerminal() {
  if (m_quickTerminal != nullptr && m_quickTerminal->isVisible()) {
    m_quickTerminal->hide();
    return;
  }

  if (m_quickTerminal == nullptr) {
    m_quickTerminal = new MainWindow(this, nullptr, {}, true,
                                     MainWindow::Role::QuickTerminal);
  }
  showQuickTerminal(m_quickTerminal,
                    QuickTerminalSettings::fromConfig(config()));
}

bool GhosttyApp::isEnabled(Preference preference) const {
  return m_preferences.at(static_cast<size_t>(preference));
}

void GhosttyApp::setEnabled(Preference preference, bool enabled) {
  const auto index = static_cast<size_t>(preference);
  openSettings().setValue(QLatin1StringView(preferenceSettings.at(index).key),
                          enabled);
  m_preferences.at(index) = enabled;
  emit preferenceChanged(preference);
}

bool GhosttyApp::performBindingAction(const QString& action) {
  if (action == QStringLiteral("toggle_quick_terminal")) {
    toggleQuickTerminal();
    return true;
  }

  auto* window = qobject_cast<MainWindow*>(QApplication::activeWindow());
  if (window == nullptr) {
    for (MainWindow* candidate : m_windows) {
      if (candidate->isVisible()) {
        window = candidate;
        break;
      }
    }
  }
  TerminalWidget* terminal =
      window != nullptr ? window->activeTerminal() : nullptr;
  return terminal != nullptr && terminal->runBindingAction(action);
}

void GhosttyApp::runStandalone(const QStringList& arguments,
                               const QString& directory) {
  if (!QProcess::startDetached(QStringLiteral("qhostty"), arguments,
                               directory)) {
    qWarning() << "Cannot start qhostty";
  }
}

bool GhosttyApp::usesDesktopColors() const {
  return openSettings().value(desktopColorsKey, false).toBool();
}

void GhosttyApp::setUsesDesktopColors(bool enabled) {
  openSettings().setValue(desktopColorsKey, enabled);
  updateDesktopConfig();
}

bool GhosttyApp::usesDesktopFont() const {
  return openSettings().value(desktopFontKey, false).toBool();
}

void GhosttyApp::setUsesDesktopFont(bool enabled) {
  openSettings().setValue(desktopFontKey, enabled);
  updateDesktopConfig();
}

qhostty::DesktopConfig GhosttyApp::readDesktopConfig() const {
  qhostty::DesktopConfig config;
  qhostty::addDesktopCursor(config);
  if (usesDesktopFont()) {
    qhostty::addDesktopFont(config);
  }
  if (usesDesktopColors()) {
    config.overrides = qhostty::desktopColorConfig();
  }
  return config;
}

void GhosttyApp::updateDesktopConfig() {
  const qhostty::DesktopConfig desktop = readDesktopConfig();
  // The reload can change the palette again, so this ends the loop.
  if (desktop == m_desktopConfig) {
    return;
  }
  m_desktopConfig = desktop;
  applyConfigFiles();
}

void GhosttyApp::desktopStyleChanged() {
  // Qt reads the new settings after the same signal.
  m_paletteTimer->start(desktopStyleDelay);
}

QSettings GhosttyApp::openSettings() const {
  // The host has its own settings.
  return isEmbedded()
             ? QSettings(QStringLiteral("dr460nf1r3"),
                         QStringLiteral("io.github.dr460nf1r3.qhostty"))
             : QSettings();
}

void GhosttyApp::showSettings() {
  if (isEmbedded()) {
    runStandalone(
        {LaunchRequest::argumentFor(LaunchRequest::Action::Settings)});
    return;
  }
  if (m_settings == nullptr) {
    m_settings = new qhostty::SettingsWindow(
        [this] { reloadConfig(); },
        QString::fromUtf8(m_desktopConfig.fontFamily));
  }
  showWindow(m_settings);
}

MainWindow* GhosttyApp::activate(const QStringList& arguments,
                                 const QString& workingDirectory) {
  LaunchRequest options = LaunchRequest::parse(arguments, workingDirectory);
  switch (options.action) {
    case LaunchRequest::Action::Settings:
      showSettings();
      return nullptr;
    case LaunchRequest::Action::ToggleQuickTerminal:
      toggleQuickTerminal();
      return nullptr;
    case LaunchRequest::Action::OpenSsh:
      openSshLink(options.sshLink);
      return nullptr;
    case LaunchRequest::Action::NewWindow:
    case LaunchRequest::Action::NewTab:
    case LaunchRequest::Action::NewSplit:
      break;
  }
  std::optional<qhostty::Preset> preset = std::nullopt;
  if (!options.preset.isEmpty()) {
    preset = qhostty::findPreset(options.preset);
    if (!preset) {
      qWarning().noquote() << "There is no preset" << options.preset;
      return nullptr;
    }
    if (!options.command.isEmpty()) {
      preset->command = options.command;
    }
    if (options.choosesDirectory) {
      preset->directory = options.workingDirectory;
    }
    const qhostty::TerminalStart start = qhostty::presetStart(*preset);
    options.command = start.command;
    if (options.choosesDirectory || !start.directory.isEmpty()) {
      options.workingDirectory = start.directory;
    }
  }
  const qhostty::TerminalStart start{
      .directory = options.workingDirectory,
      .command = options.command,
      .initialInput = options.initialInput,
      .fontSize = options.fontSize,
      .waitAfterCommand = options.waitAfterCommand,
      .ownConfig = loadOwnConfig(options.options),
  };
  if (options.action == LaunchRequest::Action::NewSplit) {
    TerminalWidget* source =
        options.valid ? terminalForNewSplit(options.surfaceId) : nullptr;
    TerminalTab* tab = TerminalTab::tabOf(source);
    if (tab == nullptr) {
      qWarning("There is no terminal for the new split");
      return nullptr;
    }
    tab->newSplit(source, options.splitDirection, start);
    return MainWindow::ownerOf(tab);
  }

  MainWindow* window = nullptr;
  if (options.action == LaunchRequest::Action::NewTab) {
    window = openTab(start);
  } else {
    window = createWindow(start);
    showWindow(window);
  }
  if (!options.title.isEmpty()) {
    window->currentTab()->setTitleOverride(options.title);
  }
  if (preset) {
    window->currentTab()->setColorRole(preset->colorRole);
  }
  return window;
}

MainWindow* GhosttyApp::windowForNewTab() const {
  auto* active = qobject_cast<MainWindow*>(QApplication::activeWindow());
  if (active != nullptr && !active->isQuickTerminal()) {
    return active;
  }
  const auto last = std::find_if(
      m_windows.crbegin(), m_windows.crend(), [this](const MainWindow* window) {
        return !window->isQuickTerminal() &&
               m_activities->isInCurrentActivity(window);
      });
  return last == m_windows.crend() ? nullptr : *last;
}

TerminalWidget* GhosttyApp::terminalForNewSplit(quint64 surfaceId) const {
  if (surfaceId == 0) {
    const MainWindow* window = windowForNewTab();
    return window == nullptr ? nullptr : window->activeTerminal();
  }
  const auto found = std::find_if(
      m_surfaces.cbegin(), m_surfaces.cend(),
      [surfaceId](const TerminalWidget* terminal) {
        return terminal->surface() != nullptr &&
               ghostty_surface_id(terminal->surface()) == surfaceId;
      });
  return found == m_surfaces.cend() ? nullptr : *found;
}

QDialog* GhosttyApp::openSshLink(const QString& link) {
  const std::optional<qhostty::SshLink> target = qhostty::SshLink::parse(link);
  if (!target) {
    qWarning() << "Ignoring an invalid SSH link";
    return nullptr;
  }
  if (m_sshQuestion != nullptr) {
    return nullptr;
  }
  m_sshQuestion = new QMessageBox(
      QMessageBox::Question, tr("Open SSH Connection"),
      tr("Connect to %1?").arg(target->displayName()), QMessageBox::Cancel);
  m_sshQuestion->setAttribute(Qt::WA_DeleteOnClose);
  m_sshQuestion->setTextFormat(Qt::PlainText);
  m_sshQuestion->setInformativeText(
      tr("Another application or a web page opened this link."));
  m_sshQuestion->addButton(tr("Connect"), QMessageBox::AcceptRole)
      ->setIcon(QIcon::fromTheme(QStringLiteral("network-connect")));
  m_sshQuestion->setDefaultButton(QMessageBox::Cancel);
  connect(m_sshQuestion, &QDialog::accepted, this,
          [this, command = target->command()] {
            // The wait keeps an error message of ssh on the screen.
            openTab({.command = command, .waitAfterCommand = true});
          });
  showWindow(m_sshQuestion);
  return m_sshQuestion;
}

MainWindow* GhosttyApp::openTab(qhostty::TerminalStart start) {
  MainWindow* window = windowForNewTab();
  if (window == nullptr) {
    start.context = GHOSTTY_SURFACE_CONTEXT_WINDOW;
    window = createWindow(start);
  } else {
    start.context = GHOSTTY_SURFACE_CONTEXT_TAB;
    window->addTab(std::move(start));
  }
  showWindow(window);
  return window;
}

bool GhosttyApp::setTabTitleFormat(const qhostty::TabTitleFormat& format) {
  QSettings settings = openSettings();
  const bool saved = format.save(settings);
  m_tabTitleFormat = format;
  emit tabTitleFormatChanged();
  return saved;
}

void GhosttyApp::openEditor(QDialog* dialog,
                            const std::function<bool()>& save,
                            const QString& failure) {
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, &QDialog::accepted, this, [dialog, save, failure] {
    if (!save()) {
      if (auto* window = qobject_cast<MainWindow*>(dialog->parentWidget())) {
        window->showToast(failure);
      }
    }
  });
  dialog->open();
}

void GhosttyApp::editTabColorRules(QWidget* parent) {
  auto* dialog =
      new qhostty::TabColorRulesDialog(m_tabColorRules->rules(), parent);
  openEditor(
      dialog, [this, dialog] { return m_tabColorRules->save(dialog->rules()); },
      tr("Cannot save the tab color rules"));
}

void GhosttyApp::editTabTitles(QWidget* parent) {
  auto* dialog = new qhostty::TabTitleDialog(m_tabTitleFormat, parent);
  openEditor(
      dialog, [this, dialog] { return setTabTitleFormat(dialog->format()); },
      tr("Cannot save the tab titles"));
}

void GhosttyApp::editTextPatterns(QWidget* parent) {
  auto* dialog =
      new qhostty::TextPatternsDialog(qhostty::loadTextPatterns(), parent);
  openEditor(
      dialog,
      [dialog] { return qhostty::saveTextPatterns(dialog->patterns()); },
      tr("Cannot save the text patterns"));
}

void GhosttyApp::registerWindow(MainWindow* window) {
  if (!m_windows.contains(window)) {
    m_windows.append(window);
    m_activities->add(window);
    m_session.windowOpened();
  }
}

void GhosttyApp::unregisterWindow(MainWindow* window) {
  m_windows.removeAll(window);
  m_activities->remove(window);
}

bool GhosttyApp::endsWithout(const MainWindow* window) const {
  return qhostty::configValue<bool>(config(), "quit-after-last-window-closed")
             .value_or(true) &&
         std::none_of(m_windows.cbegin(), m_windows.cend(),
                      [window](const MainWindow* other) {
                        // A window without tabs is about to close.
                        return other != window && !other->isQuickTerminal() &&
                               !other->tabs().isEmpty();
                      });
}

void GhosttyApp::registerSurface(TerminalWidget* widget) {
  m_surfaces.insert(widget);
}

void GhosttyApp::unregisterSurface(TerminalWidget* widget) {
  m_surfaces.remove(widget);
  m_notifications->dismiss(widget);
  m_launcherProgress->set(widget, std::nullopt);
  m_sleepInhibitor->setWatched(widget, false);
  m_freeMemoryTimer->start();
}

void GhosttyApp::wakeupCallback(void* userdata) {
  static_cast<GhosttyApp*>(userdata)->scheduleTick();
}

bool GhosttyApp::actionCallback(ghostty_app_t app,
                                ghostty_target_s target,
                                ghostty_action_s action) {
  auto* self = static_cast<GhosttyApp*>(ghostty_app_userdata(app));
  return self != nullptr && self->handleAction(target, action);
}

ghostty_clipboard_read_result_e GhosttyApp::readClipboardCallback(
    void* userdata,
    ghostty_clipboard_e location,
    void* state,
    const char* const* mimes,
    size_t mimeCount,
    bool list) {
  auto* widget = static_cast<TerminalWidget*>(userdata);
  return widget == nullptr ? GHOSTTY_CLIPBOARD_READ_UNAVAILABLE
                           : widget->clipboard()->read(location, state, mimes,
                                                       mimeCount, list);
}

void GhosttyApp::confirmReadClipboardCallback(
    void* userdata,
    const ghostty_clipboard_confirm_s* confirm,
    void* state,
    ghostty_clipboard_request_e request) {
  auto* widget = static_cast<TerminalWidget*>(userdata);
  if (widget != nullptr) {
    widget->clipboard()->confirmRead(confirm, state, request);
  }
}

void GhosttyApp::writeClipboardCallback(
    void* userdata,
    ghostty_clipboard_e location,
    const ghostty_clipboard_content_s* contents,
    size_t count,
    bool confirm) {
  auto* widget = static_cast<TerminalWidget*>(userdata);
  if (widget != nullptr) {
    widget->clipboard()->write(location, contents, count, confirm);
  }
}

void GhosttyApp::closeSurfaceCallback(void* userdata, bool processAlive) {
  auto* widget = static_cast<TerminalWidget*>(userdata);
  if (widget == nullptr) {
    return;
  }

  // A split closes at once, so that the next key of the user goes to another
  // split. A question or the end of a tab must not run in this callback.
  const bool atOnce = !processAlive && widget->splitCount() > 1 &&
                      widget->thread() == QThread::currentThread();
  QMetaObject::invokeMethod(
      widget, [widget, processAlive]() { widget->requestClose(processAlive); },
      atOnce ? Qt::DirectConnection : Qt::QueuedConnection);
}

bool GhosttyApp::handleAction(ghostty_target_s target,
                              ghostty_action_s action) {
  TerminalWidget* widget = widgetForTarget(target);
  if (widget != nullptr) {
    const std::optional<bool> result = widget->handleAction(action);
    if (result.has_value()) {
      return result.value();
    }
  }

  MainWindow* window =
      widget != nullptr
          ? qobject_cast<MainWindow*>(widget->window())
          : qobject_cast<MainWindow*>(QApplication::activeWindow());
  if (target.tag == GHOSTTY_TARGET_SURFACE && window != nullptr) {
    const std::optional<bool> result = window->handleAction(widget, action);
    if (result.has_value()) {
      return result.value();
    }
  }

  if (isEmbedded()) {
    if (EmbeddedTabs* tabs = EmbeddedTabs::of(widget)) {
      const std::optional<bool> result = tabs->handleAction(widget, action);
      if (result.has_value()) {
        return result.value();
      }
    }
    switch (action.tag) {
      case GHOSTTY_ACTION_NEW_WINDOW:
        runStandalone(
            {LaunchRequest::argumentFor(LaunchRequest::Action::NewWindow)},
            widget != nullptr
                ? qhostty::existingDirectory(widget->workingDirectory())
                : QString());
        return true;
      // The windows belong to the host application.
      case GHOSTTY_ACTION_CLOSE_WINDOW:
      case GHOSTTY_ACTION_FLOAT_WINDOW:
      case GHOSTTY_ACTION_MOVE_TAB_TO_NEW_WINDOW:
      case GHOSTTY_ACTION_PROMPT_TITLE:
      case GHOSTTY_ACTION_RESET_WINDOW_SIZE:
      case GHOSTTY_ACTION_RESIZE_WINDOW:
      case GHOSTTY_ACTION_SET_WINDOW_TITLE:
      case GHOSTTY_ACTION_TOGGLE_COMMAND_PALETTE:
      case GHOSTTY_ACTION_TOGGLE_FULLSCREEN:
      case GHOSTTY_ACTION_TOGGLE_MAXIMIZE:
      case GHOSTTY_ACTION_TOGGLE_TAB_OVERVIEW:
      case GHOSTTY_ACTION_TOGGLE_WINDOW_DECORATIONS:
      case GHOSTTY_ACTION_QUIT:
      case GHOSTTY_ACTION_QUIT_TIMER:
      case GHOSTTY_ACTION_CLOSE_ALL_WINDOWS:
      case GHOSTTY_ACTION_TOGGLE_QUICK_TERMINAL:
      case GHOSTTY_ACTION_TOGGLE_VISIBILITY:
      case GHOSTTY_ACTION_SET_WINDOW_THEME:
        return false;
      default:
        break;
    }
  }

  switch (action.tag) {
    case GHOSTTY_ACTION_QUIT:
    case GHOSTTY_ACTION_CLOSE_ALL_WINDOWS:
      return closeAllWindows();
    case GHOSTTY_ACTION_NEW_TAB:
      createWindow();
      return true;
    case GHOSTTY_ACTION_NEW_WINDOW: {
      createWindow(qhostty::TerminalStart::inheriting(
          widget, GHOSTTY_SURFACE_CONTEXT_WINDOW));
      return true;
    }
    case GHOSTTY_ACTION_GOTO_WINDOW:
      return goToWindow(window, action.action.goto_window);
    case GHOSTTY_ACTION_TOGGLE_QUICK_TERMINAL:
      toggleQuickTerminal();
      return true;
    case GHOSTTY_ACTION_TOGGLE_VISIBILITY:
      toggleVisibility();
      return true;
    case GHOSTTY_ACTION_RENDER:
      for (TerminalWidget* surface : m_surfaces) {
        (void)surface->handleAction(action);
      }
      return true;
    case GHOSTTY_ACTION_DESKTOP_NOTIFICATION: {
      const auto& notification = action.action.desktop_notification;
      sendNotification(Notifications::Event::Program, widgetForTarget(target),
                       QString::fromUtf8(notification.title),
                       QString::fromUtf8(notification.body));
      return true;
    }
    case GHOSTTY_ACTION_TOGGLE_BACKGROUND_OPACITY:
      return toggleBackgroundOpacity();
    case GHOSTTY_ACTION_SET_WINDOW_THEME:
      // Kept across config reloads, as in GTK Ghostty.
      m_windowTheme = action.action.set_window_theme;
      applyWindowTheme();
      for (MainWindow* candidate : m_windows) {
        candidate->applyConfig(config());
      }
      return true;
    case GHOSTTY_ACTION_OPEN_CONFIG:
      return openConfig(action.action.open_config);
    case GHOSTTY_ACTION_RELOAD_CONFIG:
      return handleReload(widget, action.action.reload_config.soft);
    case GHOSTTY_ACTION_CONFIG_CHANGE:
      if (target.tag != GHOSTTY_TARGET_APP) {
        return false;
      }
      configChanged(action.action.config_change.config);
      return true;
    case GHOSTTY_ACTION_QUIT_TIMER:
      if (action.action.quit_timer == GHOSTTY_QUIT_TIMER_STOP) {
        m_quitTimer->stop();
      } else {
        startQuitTimer();
      }
      return true;
    case GHOSTTY_ACTION_CHECK_FOR_UPDATES:
      checkForUpdates(QApplication::activeWindow());
      return true;
    case GHOSTTY_ACTION_SECURE_INPUT:
      // Ghostty also sends this when a program asks for a password. X11 has no
      // protection: other programs can read the keys in spite of a grab.
      // Wayland compositors give the keys only to the focused window.
      return false;
    case GHOSTTY_ACTION_SHOW_GTK_INSPECTOR:
      qWarning() << "The GTK inspector is unavailable in the Qt frontend";
      return false;
    case GHOSTTY_ACTION_UNDO:
      return m_closedItems->undo();
    case GHOSTTY_ACTION_REDO:
      return m_closedItems->redo();
    default:
      qWarning() << "Unhandled Ghostty action tag" << action.tag;
      return false;
  }
}

void GhosttyApp::paletteChanged() {
  // Each terminal reports the same change.
  m_paletteTimer->start(0);
}

void GhosttyApp::sendNotification(Notifications::Event event,
                                  TerminalWidget* source,
                                  const QString& title,
                                  const QString& body) {
  m_notifications->send(event, source, title, body);
}

bool GhosttyApp::confirmClose(QWidget* parent,
                              qhostty::CloseScope scope,
                              const TerminalList& terminals) {
  QList<QPointer<const TerminalWidget>> asked;
  while (true) {
    bool isNew = false;
    QStringList programs;
    for (const TerminalWidget* terminal : terminals()) {
      if (!terminal->hasRunningProcess()) {
        continue;
      }
      if (!asked.contains(terminal)) {
        asked.append(terminal);
        isNew = true;
      }
      if (const QString program = terminal->foregroundName();
          !program.isEmpty()) {
        programs.append(program);
      }
    }
    if (!isNew) {
      return true;
    }
    if (!askToClose(parent, scope, programs)) {
      return false;
    }
  }
}

bool GhosttyApp::askToClose(QWidget* parent,
                            qhostty::CloseScope scope,
                            const QStringList& programs) {
  const qhostty::CloseAnswer answer =
      qhostty::askToClose(parent, scope, programs);
  if (answer == qhostty::CloseAnswer::CloseAndStopAsking) {
    qhostty::ConfigStore store(qhostty::ConfigStore::defaultPath());
    if (store.load() && store.save({{QStringLiteral("confirm-close-surface"),
                                     QStringList{QStringLiteral("false")}}})) {
      reloadConfig();
    } else {
      qWarning("Cannot change confirm-close-surface: %s",
               qUtf8Printable(store.errorString()));
    }
  }
  return answer != qhostty::CloseAnswer::Keep;
}

void GhosttyApp::showAbout(QWidget* parent) {
  auto* dialog = new AboutDialog(parent);
  connect(dialog, &AboutDialog::updateCheckRequested, this,
          [this, dialog] { checkForUpdates(dialog); });
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->open();
}

void GhosttyApp::checkForUpdates(QWidget* parent) {
  auto* dialog = new qhostty::UpdateCheck(AboutDialog::version(), parent);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->open();
}

bool GhosttyApp::closeAllWindows() {
  const auto terminals = [this] {
    QList<TerminalWidget*> all;
    for (const MainWindow* window : std::as_const(m_windows)) {
      all += window->terminals();
    }
    return all;
  };
  if (!confirmClose(QApplication::activeWindow(),
                    qhostty::CloseScope::AllWindows, terminals)) {
    return false;
  }
  const QList<QPointer<MainWindow>> windows = {m_windows.cbegin(),
                                               m_windows.cend()};
  m_session.allWindowsClosing(config(), m_windows);
  m_closedItems->stop();
  for (const QPointer<MainWindow>& window : windows) {
    if (window != nullptr) {
      window->closeConfirmed();
    }
  }
  QTimer::singleShot(0, qApp, &QCoreApplication::quit);
  return true;
}

bool GhosttyApp::goToWindow(MainWindow* current,
                            ghostty_action_goto_window_e direction) {
  QList<MainWindow*> windows = m_windows;
  windows.removeIf(
      [](const MainWindow* window) { return window->isQuickTerminal(); });
  const qsizetype index = windows.indexOf(current);
  if (index < 0 || windows.size() < 2) {
    return false;
  }
  const qsizetype step = direction == GHOSTTY_GOTO_WINDOW_PREVIOUS ? -1 : 1;
  showWindow(windows.at((index + step + windows.size()) % windows.size()));
  return true;
}

void GhosttyApp::toggleVisibility() {
  QList<MainWindow*> windows = m_windows;
  windows.removeIf(
      [](const MainWindow* window) { return window->isQuickTerminal(); });
  const bool anyVisible =
      std::any_of(windows.cbegin(), windows.cend(),
                  [](const MainWindow* window) { return window->isVisible(); });
  for (MainWindow* window : windows) {
    window->setVisible(!anyVisible);
    if (!anyVisible) {
      window->raise();
    }
  }
}

bool GhosttyApp::openConfig(ghostty_action_open_config_e mode) {
  if (mode == GHOSTTY_ACTION_OPEN_CONFIG_SETTINGS) {
    showSettings();
    return true;
  }
  const QString path = qhostty::ConfigStore::defaultPath();
  if (path.isEmpty()) {
    return false;
  }
  if (mode == GHOSTTY_ACTION_OPEN_CONFIG_OS_OPEN || isEmbedded()) {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  }
  openConfigInWindow(path);
  return true;
}

void GhosttyApp::configChanged(ghostty_config_t config) {
  GhosttyConfig applied = GhosttyConfig::clone(config);
  if (!applied) {
    return;
  }
  m_config = std::move(applied);
  applyWindowTheme();
  if (m_globalShortcuts != nullptr) {
    m_globalShortcuts->refresh(this->config());
  }
  for (MainWindow* window : m_windows) {
    window->applyConfig(window->config());
  }
  if (m_quickTerminal != nullptr && m_quickTerminal->isVisible()) {
    showQuickTerminal(m_quickTerminal,
                      QuickTerminalSettings::fromConfig(this->config()));
  }
}

void GhosttyApp::startQuitTimer() {
  if (!qhostty::configValue<bool>(config(), "quit-after-last-window-closed")
           .value_or(true)) {
    return;
  }
  m_quitTimer->start(std::chrono::nanoseconds(
      qhostty::configValue<uint64_t>(config(),
                                     "quit-after-last-window-closed-delay")
          .value_or(0)));
}

void GhosttyApp::scheduleTick() {
  if (m_tickQueued.exchange(true)) {
    return;
  }

  QMetaObject::invokeMethod(this, [this] { tick(); }, Qt::QueuedConnection);
}

void GhosttyApp::tick() {
  m_tickQueued.store(false);
  if (m_app != nullptr) {
    ghostty_app_tick(m_app);
  }
}

void GhosttyApp::applyWindowTheme() {
  if (isEmbedded()) {
    return;
  }
  // As in GTK Ghostty, only light and dark force a color scheme. The
  // other values follow the desktop.
  Qt::ColorScheme scheme = Qt::ColorScheme::Unknown;
  switch (m_windowTheme) {
    case GHOSTTY_ACTION_WINDOW_THEME_LIGHT:
      scheme = Qt::ColorScheme::Light;
      break;
    case GHOSTTY_ACTION_WINDOW_THEME_DARK:
      scheme = Qt::ColorScheme::Dark;
      break;
    case GHOSTTY_ACTION_WINDOW_THEME_SYSTEM:
      break;
    default: {
      const QByteArrayView theme =
          qhostty::configText(config(), "window-theme");
      if (theme == "light") {
        scheme = Qt::ColorScheme::Light;
      } else if (theme == "dark") {
        scheme = Qt::ColorScheme::Dark;
      }
      break;
    }
  }
  if (qhostty::setApplicationColorScheme(scheme)) {
    // After the update of the configuration that can be in progress.
    QMetaObject::invokeMethod(
        this, [this] { syncColorScheme(); }, Qt::QueuedConnection);
  }
}

void GhosttyApp::syncColorScheme() {
  if (m_app == nullptr) {
    return;
  }

  const ghostty_color_scheme_e scheme =
      qhostty::applicationColorScheme() == Qt::ColorScheme::Dark
          ? GHOSTTY_COLOR_SCHEME_DARK
          : GHOSTTY_COLOR_SCHEME_LIGHT;
  // Only new surfaces take the scheme from the app.
  ghostty_app_set_color_scheme(m_app, scheme);
  for (const TerminalWidget* widget : std::as_const(m_surfaces)) {
    if (widget->surface() != nullptr) {
      ghostty_surface_set_color_scheme(widget->surface(), scheme);
    }
  }
}

TerminalWidget* GhosttyApp::widgetForTarget(ghostty_target_s target) {
  if (target.tag != GHOSTTY_TARGET_SURFACE ||
      target.target.surface == nullptr) {
    return nullptr;
  }

  return static_cast<TerminalWidget*>(
      ghostty_surface_userdata(target.target.surface));
}
