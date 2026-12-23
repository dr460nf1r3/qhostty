#pragma once

#include "NotificationBackend.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>

class TerminalWidget;

// Desktop notifications. A click on a notification shows the terminal that
// sent it, and focusing that terminal closes the notification.
class Notifications final : public QObject {
  Q_OBJECT

 public:
  using Event = NotificationEvent;

  explicit Notifications(QObject* parent = nullptr);

  // source can be null for notifications that no terminal sent.
  void send(Event event,
            TerminalWidget* source,
            const QString& title,
            const QString& body);
  void dismiss(TerminalWidget* source);

 private:
  NotificationBackend* m_backend;
  // The bell has its own limit, so it does not hide a message.
  QHash<TerminalWidget*, QElapsedTimer> m_lastSent;
  QHash<TerminalWidget*, QElapsedTimer> m_lastBell;
};
