#include "NotificationBackend.h"

#include "TerminalWidget.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QStringList>
#include <QVariantMap>

namespace {
const QString service = QStringLiteral("org.freedesktop.Notifications");
const QString path = QStringLiteral("/org/freedesktop/Notifications");

QDBusMessage call(const QString& method) {
  return QDBusMessage::createMethodCall(service, path, service, method);
}

class DBusNotificationBackend final : public NotificationBackend {
  Q_OBJECT

 public:
  explicit DBusNotificationBackend(QObject* parent);

  void show(NotificationEvent event,
            TerminalWidget* source,
            const QString& title,
            const QString& body) override;
  void dismiss(TerminalWidget* source) override;

 private slots:
  void onActionInvoked(uint id, const QString& action);
  void onActivationToken(uint id, const QString& token);
  void onClosed(uint id, uint reason);

 private:
  void onSent(QDBusPendingCallWatcher* watcher);
  void closeNotification(uint id);

  // Notifications of terminals that have no ID yet. No terminal means that
  // it dismissed the notification.
  QHash<QDBusPendingCallWatcher*, QPointer<TerminalWidget>> m_sending;
  QHash<uint, QPointer<TerminalWidget>> m_sources;
  QHash<uint, QString> m_tokens;
  bool m_actions = false;
  bool m_markup = false;
};

DBusNotificationBackend::DBusNotificationBackend(QObject* parent)
    : NotificationBackend(parent) {
  QDBusConnection bus = QDBusConnection::sessionBus();
  bus.connect(service, path, service, QStringLiteral("ActionInvoked"), this,
              SLOT(onActionInvoked(uint, QString)));
  bus.connect(service, path, service, QStringLiteral("ActivationToken"), this,
              SLOT(onActivationToken(uint, QString)));
  bus.connect(service, path, service, QStringLiteral("NotificationClosed"),
              this, SLOT(onClosed(uint, uint)));

  auto* watcher = new QDBusPendingCallWatcher(
      bus.asyncCall(call(QStringLiteral("GetCapabilities"))), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this](QDBusPendingCallWatcher* finished) {
            const QDBusPendingReply<QStringList> reply = *finished;
            if (reply.isValid()) {
              m_actions = reply.value().contains(QStringLiteral("actions"));
              m_markup = reply.value().contains(QStringLiteral("body-markup"));
            }
            finished->deleteLater();
          });
}

void DBusNotificationBackend::show(NotificationEvent event,
                                   TerminalWidget* source,
                                   const QString& title,
                                   const QString& body) {
  // Ghostty has its own options for the bell.
  if (event == NotificationEvent::Bell) {
    return;
  }
  QStringList actions;
  if (m_actions && source != nullptr) {
    actions << QStringLiteral("default") << tr("Show Terminal");
  }
  QVariantMap hints;
  hints.insert(QStringLiteral("desktop-entry"),
               QGuiApplication::desktopFileName());

  QDBusMessage message = call(QStringLiteral("Notify"));
  message << QGuiApplication::applicationDisplayName() << uint(0)
          << QGuiApplication::desktopFileName() << title
          << (m_markup ? body.toHtmlEscaped() : body) << actions << hints
          << int(-1);
  auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(message), this);
  if (source != nullptr) {
    m_sending.insert(watcher, source);
  }
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          &DBusNotificationBackend::onSent);
}

void DBusNotificationBackend::onSent(QDBusPendingCallWatcher* watcher) {
  const QDBusPendingReply<uint> reply = *watcher;
  watcher->deleteLater();
  const auto sending = m_sending.constFind(watcher);
  if (sending == m_sending.cend()) {
    return;
  }
  const QPointer<TerminalWidget> source = *sending;
  m_sending.erase(sending);
  if (!reply.isValid()) {
    return;
  }
  if (source != nullptr) {
    m_sources.insert(reply.value(), source);
  } else {
    closeNotification(reply.value());
  }
}

void DBusNotificationBackend::closeNotification(uint id) {
  QDBusMessage message = call(QStringLiteral("CloseNotification"));
  message << id;
  QDBusConnection::sessionBus().asyncCall(message);
}

void DBusNotificationBackend::dismiss(TerminalWidget* source) {
  for (QPointer<TerminalWidget>& sending : m_sending) {
    if (sending == source) {
      sending.clear();
    }
  }
  for (auto it = m_sources.begin(); it != m_sources.end();) {
    if (it.value() == source || it.value() == nullptr) {
      closeNotification(it.key());
      m_tokens.remove(it.key());
      it = m_sources.erase(it);
    } else {
      ++it;
    }
  }
}

void DBusNotificationBackend::onActivationToken(uint id, const QString& token) {
  if (m_sources.contains(id)) {
    m_tokens.insert(id, token);
  }
}

void DBusNotificationBackend::onActionInvoked(uint id, const QString& action) {
  const QPointer<TerminalWidget> source = m_sources.value(id);
  const QString token = m_tokens.take(id);
  if (action != QStringLiteral("default") || source == nullptr) {
    return;
  }
  present(source, token);
}

void DBusNotificationBackend::onClosed(uint id, uint) {
  m_sources.remove(id);
  m_tokens.remove(id);
}

}  // namespace

NotificationBackend* NotificationBackend::create(QObject* parent) {
  return new DBusNotificationBackend(parent);
}

#include "NotificationBackendDBus.moc"
