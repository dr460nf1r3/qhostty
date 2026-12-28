#include "Notifications.h"

#include "ActivationToken.h"
#include "TerminalWidget.h"
#include "TextLimit.h"

#include <chrono>

namespace {
using namespace std::chrono_literals;

constexpr std::chrono::milliseconds minimumInterval = 2s;
constexpr qsizetype maximumTitleLength = 256;
constexpr qsizetype maximumBodyLength = 8192;
}  // namespace

void NotificationBackend::present(TerminalWidget* source,
                                  const QString& activationToken) {
  qhostty::setActivationToken(activationToken);
  source->present();
}

Notifications::Notifications(QObject* parent)
    : QObject(parent), m_backend(NotificationBackend::create(this)) {}

void Notifications::send(Event event,
                         TerminalWidget* source,
                         const QString& title,
                         const QString& body) {
  // A program in the terminal decides when and what to notify, so limit how
  // often and how much.
  QElapsedTimer& last =
      event == Event::Bell ? m_lastBell[source] : m_lastSent[source];
  if (last.isValid() && !last.hasExpired(minimumInterval.count())) {
    return;
  }
  last.start();
  m_backend->show(event, source,
                  qhostty::limitedText(title, maximumTitleLength),
                  qhostty::limitedText(body, maximumBodyLength));
}

void Notifications::dismiss(TerminalWidget* source) {
  m_lastSent.remove(source);
  m_lastBell.remove(source);
  m_backend->dismiss(source);
}
