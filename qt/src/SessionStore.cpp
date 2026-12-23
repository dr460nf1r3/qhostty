#include "SessionStore.h"

#include "ConfigReader.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace qhostty {
namespace {

const QString windowsKey = QStringLiteral("windows");

QString stateDirectory() {
  const QString path = qEnvironmentVariable("XDG_STATE_HOME");
  return QDir::isAbsolutePath(path)
             ? path
             : QDir::home().filePath(QStringLiteral(".local/state"));
}

}  // namespace

SessionStore::SessionStore(const QString& appId) {
  if (!appId.isEmpty()) {
    m_path = QStringLiteral("%1/qhostty/session-%2.json")
                 .arg(stateDirectory(), appId);
  }
}

SessionStore::Mode SessionStore::mode(ghostty_config_t config) {
  const QByteArrayView value = configText(config, "window-save-state");
  if (value == "never") {
    return Mode::Never;
  }
  return value == "always" ? Mode::Always : Mode::Default;
}

bool SessionStore::desktopSessionEnds() {
#if QT_CONFIG(sessionmanager)
  if (qGuiApp->isSavingSession()) {
    return true;
  }
#endif
  const QDBusConnection bus = QDBusConnection::sessionBus();
  return bus.isConnected() && bus.interface()->isServiceRegistered(
                                  QStringLiteral("org.kde.Shutdown"));
}

void SessionStore::save(const QJsonArray& windows) const {
  if (m_path.isEmpty() || windows.isEmpty()) {
    return;
  }
  const QString directory = QFileInfo(m_path).path();
  if (!QDir().mkpath(directory)) {
    qWarning().noquote() << "Cannot create the folder" << directory;
    return;
  }
  // The titles and folders are private.
  QSaveFile file(m_path);
  if (!file.open(QIODevice::WriteOnly) ||
      !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
      file.write(QJsonDocument(QJsonObject{{windowsKey, windows}})
                     .toJson(QJsonDocument::Compact)) < 0 ||
      !file.commit()) {
    qWarning().noquote() << "Cannot save the session:" << file.errorString();
  }
}

QJsonArray SessionStore::take() const {
  if (m_path.isEmpty()) {
    return {};
  }
  QFile file(m_path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QJsonParseError error;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &error);
  file.close();
  if (error.error != QJsonParseError::NoError) {
    qWarning().noquote() << "Cannot read the last session:"
                         << error.errorString();
  }
  remove();
  return document.object().value(windowsKey).toArray();
}

void SessionStore::remove() const {
  QFile file(m_path);
  // Else the windows would come back again.
  if (!m_path.isEmpty() && file.exists() && !file.remove()) {
    qWarning().noquote() << "Cannot remove the last session:"
                         << file.errorString();
  }
}

}  // namespace qhostty
