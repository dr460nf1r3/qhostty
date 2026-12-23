#include "QuitTimer.h"

#include <QTimer>

#include <algorithm>
#include <limits>

namespace {
constexpr std::chrono::milliseconds maximumStep((std::numeric_limits<int>::max)());
}

QuitTimer::QuitTimer(QObject* parent)
    : QObject(parent), m_timer(new QTimer(this)) {
  m_timer->setSingleShot(true);
  connect(m_timer, &QTimer::timeout, this, &QuitTimer::next);
}

void QuitTimer::start(std::chrono::nanoseconds delay) {
  m_remaining = std::chrono::ceil<std::chrono::milliseconds>(delay);
  const std::chrono::milliseconds step = (std::min)(m_remaining, maximumStep);
  m_remaining -= step;
  m_timer->start(step);
}

void QuitTimer::stop() {
  m_timer->stop();
}

void QuitTimer::next() {
  if (m_remaining > std::chrono::milliseconds::zero()) {
    start(m_remaining);
  } else {
    emit expired();
  }
}
