#include "TouchInput.h"

#include <QApplication>
#include <QLineF>
#include <QList>
#include <QPointingDevice>
#include <QStyleHints>
#include <QTimer>
#include <QTouchEvent>

#include <cmath>
#include <utility>

namespace {
// The change of the distance for one font size step.
constexpr qreal zoomStep = 1.1;
}  // namespace

TouchInput::TouchInput(QObject* parent)
    : QObject(parent), m_longPress(new QTimer(this)) {
  m_longPress->setSingleShot(true);
  connect(m_longPress, &QTimer::timeout, this, [this] {
    m_state = State::Idle;
    emit longPressed(m_position);
  });
}

bool TouchInput::handle(const QTouchEvent& event) {
  if (event.pointingDevice() == nullptr ||
      event.pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen) {
    return false;
  }
  switch (event.type()) {
    case QEvent::TouchBegin:
      m_state = State::Pressed;
      m_position = event.points().constFirst().position();
      m_longPress->start(
          QGuiApplication::styleHints()->mousePressAndHoldInterval());
      update(event);
      break;
    case QEvent::TouchUpdate:
      update(event);
      break;
    case QEvent::TouchEnd:
      finish();
      break;
    default:
      m_longPress->stop();
      m_state = State::Idle;
      break;
  }
  return true;
}

void TouchInput::update(const QTouchEvent& event) {
  QList<QPointF> fingers;
  for (const QEventPoint& point : event.points()) {
    if (point.state() != QEventPoint::State::Released) {
      fingers.append(point.position());
    }
  }
  if (m_state == State::Idle || fingers.isEmpty()) {
    return;
  }

  if (fingers.size() > 1) {
    m_longPress->stop();
    const qreal distance = QLineF(fingers.at(0), fingers.at(1)).length();
    if (m_state != State::Zooming || m_distance <= 0) {
      m_state = State::Zooming;
      m_distance = distance;
    } else if (distance > 0) {
      const int steps = static_cast<int>(std::log(distance / m_distance) /
                                         std::log(zoomStep));
      if (steps != 0) {
        m_distance *= std::pow(zoomStep, steps);
        emit zoomed(steps);
      }
    }
    return;
  }

  const QPointF delta = fingers.constFirst() - m_position;
  if (m_state == State::Pressed &&
      delta.manhattanLength() >= QApplication::startDragDistance()) {
    m_longPress->stop();
    m_state = State::Scrolling;
  }
  if (m_state == State::Scrolling) {
    m_position = fingers.constFirst();
    emit scrolled(m_position, delta);
  }
}

void TouchInput::finish() {
  m_longPress->stop();
  if (std::exchange(m_state, State::Idle) == State::Pressed) {
    emit tapped(m_position);
  }
}
