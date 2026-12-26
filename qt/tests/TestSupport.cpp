#include "TestSupport.h"

#include "TerminalWidget.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryFile>
#include <QTimer>

#include <cstdlib>
#include <memory>

namespace {

constexpr auto configHomeVariable = "XDG_CONFIG_HOME";

void setConfigHome(const QByteArray& path) {
  qputenv(configHomeVariable, path);
  ghostty_sync_environ();
}

}  // namespace

ghostty_config_t configFromText(const QByteArray& contents) {
  QTemporaryFile file;
  if (!file.open() || file.write(contents) != contents.size() ||
      !file.flush()) {
    return nullptr;
  }
  ghostty_config_t config = ghostty_config_new();
  if (config != nullptr) {
    ghostty_config_load_file(config, file.fileName().toUtf8().constData());
    ghostty_config_finalize(config);
  }
  return config;
}

bool changeConfig(TerminalWidget* terminal, const QByteArray& contents) {
  ghostty_config_t config = configFromText(contents);
  if (config == nullptr) {
    return false;
  }
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_CONFIG_CHANGE;
  action.action.config_change.config = config;
  const bool changed = terminal->handleAction(action).value_or(false);
  ghostty_config_free(config);
  return changed;
}

void answerNextQuestion(QMessageBox::StandardButton answer,
                        const std::function<void(const QMessageBox&)>& look) {
  QTimer::singleShot(0, qApp, [answer, look] {
    auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
    QVERIFY(box != nullptr);
    look(*box);
    box->button(answer)->click();
  });
}

ConfigHome::ConfigHome(const QByteArray& contents)
    : m_previous(qgetenv(configHomeVariable)) {
  m_valid = m_directory.isValid() &&
            QDir(m_directory.path()).mkpath(QStringLiteral("ghostty")) &&
            write(contents);
  setConfigHome(m_directory.path().toUtf8());
}

bool ConfigHome::write(const QByteArray& contents) const {
  QFile file(m_directory.filePath(QStringLiteral("ghostty/config")));
  return file.open(QIODevice::WriteOnly) &&
         file.write(contents) == contents.size();
}

ConfigHome::~ConfigHome() {
  setConfigHome(m_previous);
}

int runTests(int argc, char** argv, QObject* (*create)()) {
  const QTemporaryDir configHome;
  if (!configHome.isValid()) {
    return EXIT_FAILURE;
  }
  qputenv(configHomeVariable, configHome.path().toUtf8());
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                     configHome.path());
  QCoreApplication::setOrganizationName(QStringLiteral("qhostty-test"));
  QCoreApplication::setApplicationName(QStringLiteral("qhostty-test"));
  // Qt Test sets this later. A new variable moves the environment, which the
  // core has read by then.
  qputenv("QT_QTESTLIB_RUNNING", "1");
  if (ghostty_init(static_cast<uintptr_t>(argc), argv) != GHOSTTY_SUCCESS) {
    return EXIT_FAILURE;
  }
  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  QApplication application(argc, argv);
  const std::unique_ptr<QObject> test(create());
  return QTest::qExec(test.get(), argc, argv);
}
