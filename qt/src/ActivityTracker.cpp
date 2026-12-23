#include "ActivityTracker.h"

#include <QApplication>
#include <QTimer>

#if defined(QHOSTTY_HAS_ACTIVITIES)
#include <PlasmaActivities/Consumer>
#else
namespace KActivities {
class Consumer {};
}  // namespace KActivities
#endif

#include <chrono>

using namespace std::chrono_literals;

namespace {
// The focus and the activity change in any order.
constexpr auto settleDelay = 500ms;
}  // namespace

ActivityTracker::ActivityTracker(QObject* parent)
    : QObject(parent),
      m_consumer(std::make_unique<KActivities::Consumer>()),
      m_timer(new QTimer(this)) {
  m_timer->setSingleShot(true);
  m_timer->setInterval(settleDelay);
  connect(m_timer, &QTimer::timeout, this, [this] {
    const QWidget* window = QApplication::activeWindow();
    if (m_activities.contains(window)) {
      m_activities.insert(window, current());
    }
  });
#if defined(QHOSTTY_HAS_ACTIVITIES)
  const auto restart = [this] { m_timer->start(); };
  connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, restart);
  connect(m_consumer.get(), &KActivities::Consumer::currentActivityChanged,
          this, restart);
#endif
}

ActivityTracker::~ActivityTracker() = default;

void ActivityTracker::add(const QWidget* window) {
  m_activities.insert(window, current());
}

void ActivityTracker::remove(const QWidget* window) {
  m_activities.remove(window);
}

bool ActivityTracker::isInCurrentActivity(const QWidget* window) const {
  const QString activity = m_activities.value(window);
  const QString now = current();
  return activity.isEmpty() || now.isEmpty() || activity == now;
}

QString ActivityTracker::current() const {
#if defined(QHOSTTY_HAS_ACTIVITIES)
  return m_consumer->serviceStatus() == KActivities::Consumer::Running
             ? m_consumer->currentActivity()
             : QString();
#else
  return {};
#endif
}
