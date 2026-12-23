#include "SleepInhibitor.h"

#include "TerminalProcess.h"
#include "TerminalWidget.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QGuiApplication>
#include <QTimer>

#include <algorithm>
#include <chrono>

namespace {
using namespace std::chrono_literals;

const QString service =
    QStringLiteral("org.freedesktop.PowerManagement.Inhibit");
const QString path =
    QStringLiteral("/org/freedesktop/PowerManagement/Inhibit");

constexpr auto pollInterval = 2s;

QDBusMessage call(const QString& method) {
  return QDBusMessage::createMethodCall(service, path, service, method);
}
}  // namespace

SleepInhibitor::SleepInhibitor(QObject* parent)
    : QObject(parent), m_timer(new QTimer(this)) {
  m_timer->setInterval(pollInterval);
  connect(m_timer, &QTimer::timeout, this, &SleepInhibitor::update);
}

bool SleepInhibitor::isAvailable() {
  const QDBusConnection bus = QDBusConnection::sessionBus();
  return bus.isConnected() && bus.interface()->isServiceRegistered(service);
}

void SleepInhibitor::setWatched(TerminalWidget* terminal, bool watched) {
  if (watched) {
    m_terminals.insert(terminal);
    m_timer->start();
  } else if (!m_terminals.remove(terminal)) {
    return;
  }
  update();
  if (m_terminals.isEmpty()) {
    m_timer->stop();
  }
}

void SleepInhibitor::update() {
  m_wanted = std::any_of(m_terminals.cbegin(), m_terminals.cend(),
                         [](const TerminalWidget* terminal) {
                           return qhostty::commandPid(terminal->surface()) > 0;
                         });
  if (m_waiting) {
    return;
  }
  if (m_wanted && !m_cookie) {
    inhibit();
  } else if (!m_wanted && m_cookie) {
    release();
  }
}

void SleepInhibitor::inhibit() {
  QDBusMessage message = call(QStringLiteral("Inhibit"));
  message << QGuiApplication::applicationDisplayName()
          << tr("A command is running");
  m_waiting = true;
  auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(message), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this](QDBusPendingCallWatcher* finished) {
            const QDBusPendingReply<uint> reply = *finished;
            finished->deleteLater();
            m_waiting = false;
            if (reply.isError()) {
              // The next poll tries again.
              qWarning() << "Cannot inhibit sleep:" << reply.error().message();
              return;
            }
            m_cookie = reply.value();
            // The command can be finished before the reply.
            if (!m_wanted) {
              release();
            }
          });
}

void SleepInhibitor::release() {
  QDBusMessage message = call(QStringLiteral("UnInhibit"));
  message << *m_cookie;
  m_cookie = std::nullopt;
  QDBusConnection::sessionBus().asyncCall(message);
}
