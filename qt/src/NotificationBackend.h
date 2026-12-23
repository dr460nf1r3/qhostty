#pragma once

#include <QObject>
#include <QString>

#include <cstdint>

class TerminalWidget;

enum class NotificationEvent : std::uint8_t {
  Program,
  CommandFinished,
  Activity,
  Silence,
  Bell,
};

// Shows notifications. The build selects KNotifications, with settings for
// each event in Plasma, or org.freedesktop.Notifications.
class NotificationBackend : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(NotificationBackend)

 public:
  [[nodiscard]] static NotificationBackend* create(QObject* parent);
  ~NotificationBackend() override = default;

  // source can be null. title and body are plain text.
  virtual void show(NotificationEvent event,
                    TerminalWidget* source,
                    const QString& title,
                    const QString& body) = 0;
  virtual void dismiss(TerminalWidget* source) = 0;

 protected:
  explicit NotificationBackend(QObject* parent) : QObject(parent) {}

  // The token lets the compositor give the window the focus.
  static void present(TerminalWidget* source, const QString& activationToken);
};
