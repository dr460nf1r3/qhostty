#include "NotificationBackend.h"

#include "TerminalWidget.h"

#include <KNotification>

#include <QHash>
#include <QPointer>

namespace {

// The events in io.github.dr460nf1r3.qhostty.notifyrc.
QString eventId(NotificationEvent event) {
  switch (event) {
    case NotificationEvent::Program:
      return QStringLiteral("program");
    case NotificationEvent::CommandFinished:
      return QStringLiteral("commandFinished");
    case NotificationEvent::Activity:
      return QStringLiteral("activity");
    case NotificationEvent::Silence:
      return QStringLiteral("silence");
    case NotificationEvent::Bell:
      return QStringLiteral("bell");
  }
  Q_UNREACHABLE_RETURN(QString());
}

class KdeNotificationBackend final : public NotificationBackend {
  Q_OBJECT

 public:
  explicit KdeNotificationBackend(QObject* parent)
      : NotificationBackend(parent) {}

  void show(NotificationEvent event,
            TerminalWidget* source,
            const QString& title,
            const QString& body) override {
    // Deletes itself when it closes.
    auto* notification =
        new KNotification(eventId(event), KNotification::CloseOnTimeout);
    // A host of the KPart has another component name.
    notification->setComponentName(
        QStringLiteral("io.github.dr460nf1r3.qhostty"));
    notification->setTitle(title);
    notification->setText(body.toHtmlEscaped());
    if (source != nullptr) {
      const QPointer<TerminalWidget> owner = source;
      const KNotificationAction* action =
          notification->addDefaultAction(tr("Show Terminal"));
      connect(action, &KNotificationAction::activated, this,
              [notification, owner] {
                if (owner != nullptr) {
                  present(owner, notification->xdgActivationToken());
                }
              });
      m_open.insert(source, notification);
      connect(notification, &KNotification::closed, this,
              [this, source, notification] {
                m_open.remove(source, notification);
              });
    }
    notification->sendEvent();
  }

  void dismiss(TerminalWidget* source) override {
    const QList<KNotification*> notifications = m_open.values(source);
    m_open.remove(source);
    for (KNotification* notification : notifications) {
      notification->close();
    }
  }

 private:
  QMultiHash<TerminalWidget*, KNotification*> m_open;
};

}  // namespace

NotificationBackend* NotificationBackend::create(QObject* parent) {
  return new KdeNotificationBackend(parent);
}

#include "NotificationBackendKde.moc"
