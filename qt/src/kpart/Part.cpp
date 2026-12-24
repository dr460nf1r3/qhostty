#include "kpart/Part.h"

#include "EmbeddedTabs.h"
#include "GhosttyApp.h"
#include "TerminalAccessible.h"

#include <KPluginFactory>

#include <QAccessible>
#include <QCoreApplication>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QTranslator>
#include <QUrl>

#include <memory>

#include <ghostty_ext.h>

namespace {

// Once for each process. libghostty cannot start a second time.
bool startGhostty() {
  // libghostty looks for its files next to the executable, which is the host
  // application here.
  constexpr const char* resourcesVariable = "GHOSTTY_RESOURCES_DIR";
  const bool setResources =
      !qEnvironmentVariableIsSet(resourcesVariable) &&
      QFileInfo::exists(QStringLiteral(QHOSTTY_RESOURCES_DIR));
  if (setResources) {
    qputenv(resourcesVariable, QHOSTTY_RESOURCES_DIR);
  }
  // The arguments of the host are not for Ghostty.
  static char name[] = "qhostty";
  static char* arguments[] = {name, nullptr};
  const bool started = ghostty_init(1, arguments) == 0;
  if (setResources) {
    qunsetenv(resourcesVariable);
  }
  ghostty_sync_environ();
  if (!started) {
    return false;
  }

  QAccessible::installFactory(qhostty::terminalAccessibleFactory);
  auto* translator = new QTranslator(QCoreApplication::instance());
  if (translator->load(QLocale(), QStringLiteral("qhostty"),
                       QStringLiteral("_"), QStringLiteral(":/i18n"))) {
    QCoreApplication::installTranslator(translator);
  }
  return true;
}

// All parts of a process share the app. It goes with the last part.
std::shared_ptr<GhosttyApp> sharedApp() {
  static const bool started = startGhostty();
  static std::weak_ptr<GhosttyApp> shared;
  std::shared_ptr<GhosttyApp> app = shared.lock();
  if (app == nullptr && started) {
    app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
    if (!app->initialize()) {
      return nullptr;
    }
    shared = app;
  }
  return app;
}

}  // namespace

QhosttyPart::QhosttyPart(QWidget* parentWidget,
                         QObject* parent,
                         const KPluginMetaData& metaData)
    : KParts::ReadOnlyPart(parent, metaData), m_tabs(nullptr) {
  std::shared_ptr<GhosttyApp> app = sharedApp();
  if (app == nullptr) {
    // The host must not crash, so the part stays without a terminal.
    setWidget(new QLabel(tr("Ghostty cannot start."), parentWidget));
    return;
  }
  m_tabs = new EmbeddedTabs(std::move(app), parentWidget);
  setWidget(m_tabs);
  connect(m_tabs, &EmbeddedTabs::shortcutOverride, this,
          &QhosttyPart::overrideShortcut);
  connect(m_tabs, &EmbeddedTabs::workingDirectoryChanged, this,
          &QhosttyPart::currentDirectoryChanged);
  connect(m_tabs, &EmbeddedTabs::currentTitleChanged, this,
          &QhosttyPart::setWindowCaption);
  connect(m_tabs, &EmbeddedTabs::activityDetected, this,
          &QhosttyPart::activityDetected);
  connect(m_tabs, &EmbeddedTabs::silenceDetected, this,
          &QhosttyPart::silenceDetected);
  // The host hides its panel when the part is gone.
  connect(m_tabs, &EmbeddedTabs::lastTabClosed, this, &QObject::deleteLater);
}

void QhosttyPart::startProgram(const QString& program,
                               const QStringList& arguments) {
  if (m_tabs != nullptr) {
    m_tabs->startProgram(program, arguments);
  }
}

void QhosttyPart::showShellInDir(const QString& directory) {
  if (m_tabs != nullptr) {
    m_tabs->showShell(directory);
  }
}

void QhosttyPart::sendInput(const QString& text) {
  if (m_tabs != nullptr) {
    m_tabs->sendInput(text);
  }
}

int QhosttyPart::terminalProcessId() {
  return m_tabs == nullptr ? 0 : m_tabs->shellPid();
}

int QhosttyPart::foregroundProcessId() {
  return m_tabs == nullptr ? -1 : m_tabs->foregroundPid();
}

QString QhosttyPart::foregroundProcessName() {
  return m_tabs == nullptr ? QString() : m_tabs->foregroundName();
}

QString QhosttyPart::currentWorkingDirectory() const {
  return m_tabs == nullptr ? QString() : m_tabs->workingDirectory();
}

QVariant QhosttyPart::profileProperty(const QString& name) const {
  if (m_tabs != nullptr && name == QStringLiteral("StartInCurrentSessionDir")) {
    return m_tabs->inheritsWorkingDirectory();
  }
  return {};
}

bool QhosttyPart::openUrl(const QUrl& url) {
  if (!url.isLocalFile()) {
    return false;
  }
  const QFileInfo info(url.toLocalFile());
  showShellInDir(info.isDir() ? info.absoluteFilePath() : info.absolutePath());
  setUrl(url);
  return true;
}

void QhosttyPart::newTab() {
  if (m_tabs != nullptr) {
    m_tabs->openInheritedTab();
  }
}

void QhosttyPart::createSession(const QString&, const QString& directory) {
  if (m_tabs != nullptr) {
    m_tabs->openTab(directory);
  }
}

void QhosttyPart::setContextMenuAdditionalActions(
    const QList<QAction*>& actions) {
  if (m_tabs != nullptr) {
    m_tabs->setHostActions(actions);
  }
}

void QhosttyPart::setMonitorActivityEnabled(bool enabled) {
  if (m_tabs != nullptr) {
    m_tabs->setMonitored(Notifications::Event::Activity, enabled);
  }
}

void QhosttyPart::setMonitorSilenceEnabled(bool enabled) {
  if (m_tabs != nullptr) {
    m_tabs->setMonitored(Notifications::Event::Silence, enabled);
  }
}

bool QhosttyPart::isBlurEnabled() const {
  return m_tabs != nullptr && m_tabs->hasBlur();
}

K_PLUGIN_CLASS_WITH_JSON(QhosttyPart, "qhosttypart.json")

#include "Part.moc"
