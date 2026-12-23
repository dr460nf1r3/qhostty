#include "LauncherProgress.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QVariantMap>

#include <numeric>

LauncherProgress::LauncherProgress(bool enabled, QObject* parent)
    : QObject(parent), m_enabled(enabled) {}

LauncherProgress::~LauncherProgress() {
  m_percent.clear();
  send();
}

void LauncherProgress::set(const void* terminal, std::optional<int> percent) {
  if (percent.has_value()) {
    m_percent.insert(terminal, *percent);
  } else {
    m_percent.remove(terminal);
  }
  send();
}

std::optional<double> LauncherProgress::total() const {
  if (m_percent.isEmpty()) {
    return std::nullopt;
  }
  return std::accumulate(m_percent.cbegin(), m_percent.cend(), 0) / 100.0 /
         double(m_percent.size());
}

void LauncherProgress::send() {
  const std::optional<double> progress = total();
  if (!m_enabled || progress == m_sent) {
    return;
  }
  m_sent = progress;

  QDBusMessage message = QDBusMessage::createSignal(
      QStringLiteral("/io/github/dr460nf1r3/qhostty/LauncherEntry"),
      QStringLiteral("com.canonical.Unity.LauncherEntry"),
      QStringLiteral("Update"));
  message << QStringLiteral("application://%1.desktop")
                 .arg(QGuiApplication::desktopFileName())
          << QVariantMap{
                 {QStringLiteral("progress"), progress.value_or(0.0)},
                 {QStringLiteral("progress-visible"), progress.has_value()},
             };
  QDBusConnection::sessionBus().send(message);
}
