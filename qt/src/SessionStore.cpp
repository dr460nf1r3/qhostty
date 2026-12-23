#include "SessionStore.h"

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

#include <cstring>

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
  const char* value = nullptr;
  if (config != nullptr &&
      ghostty_config_get(config, static_cast<void*>(&value),
                         "window-save-state",
                         std::strlen("window-save-state")) &&
      value != nullptr) {
    if (std::strcmp(value, "never") == 0) {
      return Mode::Never;
    }
    if (std::strcmp(value, "always") == 0) {
      return Mode::Always;
    }
  }
  return Mode::Default;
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
  QDir().mkpath(QFileInfo(m_path).path());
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
  const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
  file.close();
  remove();
  return document.object().value(windowsKey).toArray();
}

void SessionStore::remove() const {
  if (!m_path.isEmpty()) {
    QFile::remove(m_path);
  }
}

}  // namespace qhostty
