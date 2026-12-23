#include "PortalShortcuts.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QList>
#include <QUuid>

#include <utility>

namespace {

const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
const QString path = QStringLiteral("/org/freedesktop/portal/desktop");
const QString interface =
    QStringLiteral("org.freedesktop.portal.GlobalShortcuts");

// One entry of BindShortcuts: (sa{sv}).
struct PortalShortcut {
  QString id;
  QVariantMap properties;
};

QDBusArgument& operator<<(QDBusArgument& argument,
                          const PortalShortcut& shortcut) {
  argument.beginStructure();
  argument << shortcut.id << shortcut.properties;
  argument.endStructure();
  return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument,
                                PortalShortcut& shortcut) {
  argument.beginStructure();
  argument >> shortcut.id >> shortcut.properties;
  argument.endStructure();
  return argument;
}

// D-Bus object paths allow only letters, digits and underscores.
QString randomToken() {
  return QStringLiteral("qhostty_") +
         QUuid::createUuid().toString(QUuid::Id128);
}

QDBusMessage call(const QString& method) {
  return QDBusMessage::createMethodCall(service, path, interface, method);
}

}  // namespace

Q_DECLARE_METATYPE(PortalShortcut)

namespace qhostty {

PortalShortcuts::PortalShortcuts(QHash<QString, QString> actions,
                                 QObject* parent)
    : QObject(parent), m_actions(std::move(actions)) {
  qDBusRegisterMetaType<PortalShortcut>();
  qDBusRegisterMetaType<QList<PortalShortcut>>();
  createSession();
}

QString PortalShortcuts::prepareRequest(const char* slot) {
  // Subscribe to the Response signal before the call, so that it cannot
  // arrive first. The portal defines the request path.
  QDBusConnection bus = QDBusConnection::sessionBus();
  const QString token = randomToken();
  QString sender = bus.baseService().mid(1);
  sender.replace(u'.', u'_');
  bus.connect(service,
              QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
                  .arg(sender, token),
              QStringLiteral("org.freedesktop.portal.Request"),
              QStringLiteral("Response"), this, slot);
  return token;
}

void PortalShortcuts::send(const QDBusMessage& message) {
  auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(message), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this](QDBusPendingCallWatcher* finished) {
            finished->deleteLater();
            if (!finished->isError()) {
              return;
            }
            // Without a request there is no response.
            m_creating = false;
            qWarning().noquote() << "Global shortcuts are not available:"
                                 << finished->error().message();
            if (m_closing) {
              deleteLater();
            }
          });
}

void PortalShortcuts::createSession() {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    qWarning("Global shortcuts need D-Bus");
    return;
  }
  bus.connect(
      service, path, interface, QStringLiteral("Activated"), this,
      SLOT(onActivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
  QDBusMessage message = call(QStringLiteral("CreateSession"));
  message << QVariantMap{
      {QStringLiteral("handle_token"),
       prepareRequest(SLOT(onSessionCreated(uint, QVariantMap)))},
      {QStringLiteral("session_handle_token"), randomToken()},
  };
  m_creating = true;
  send(message);
}

void PortalShortcuts::onSessionCreated(uint response,
                                       const QVariantMap& results) {
  m_creating = false;
  if (response == 0) {
    m_session = results.value(QStringLiteral("session_handle")).toString();
  } else {
    qWarning("The desktop portal did not create a shortcut session");
  }
  if (m_closing) {
    closeSession();
  } else if (!m_session.isEmpty()) {
    bindShortcuts();
  }
}

void PortalShortcuts::bindShortcuts() {
  QList<PortalShortcut> shortcuts;
  shortcuts.reserve(m_actions.size());
  for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it) {
    shortcuts.append({it.key(),
                      {{QStringLiteral("description"), it.value()},
                       {QStringLiteral("preferred_trigger"), it.key()}}});
  }
  QDBusMessage message = call(QStringLiteral("BindShortcuts"));
  message << QVariant::fromValue(QDBusObjectPath(m_session))
          << QVariant::fromValue(shortcuts) << QString()
          << QVariantMap{
                 {QStringLiteral("handle_token"),
                  prepareRequest(SLOT(onShortcutsBound(uint, QVariantMap)))}};
  send(message);
}

void PortalShortcuts::onShortcutsBound(uint response, const QVariantMap&) {
  if (response != 0) {
    qWarning("The desktop portal did not bind the global shortcuts");
  }
}

void PortalShortcuts::onActivated(const QDBusObjectPath& session,
                                  const QString& id,
                                  qulonglong,
                                  const QVariantMap&) {
  const QString action = m_actions.value(id);
  if (!m_closing && session.path() == m_session && !action.isEmpty()) {
    emit activated(action);
  }
}

void PortalShortcuts::close() {
  m_closing = true;
  // The portal would keep a session that it creates later.
  if (!m_creating) {
    closeSession();
  }
}

void PortalShortcuts::closeSession() {
  if (!m_session.isEmpty()) {
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        service, m_session, QStringLiteral("org.freedesktop.portal.Session"),
        QStringLiteral("Close")));
  }
  deleteLater();
}

}  // namespace qhostty
