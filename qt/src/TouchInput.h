#pragma once

#include <QObject>
#include <QPointF>

#include <cstdint>

class QTimer;
class QTouchEvent;

// Recognizes the gestures of a touchscreen: tap, long press, scrolling with
// one finger, and zooming with two.
class TouchInput final : public QObject {
  Q_OBJECT

 public:
  explicit TouchInput(QObject* parent = nullptr);

  // False if the event is not from a touchscreen.
  bool handle(const QTouchEvent& event);

 signals:
  void tapped(const QPointF& position);
  void longPressed(const QPointF& position);
  void scrolled(const QPointF& position, const QPointF& delta);
  // Positive steps make the text larger.
  void zoomed(int steps);

 private:
  enum class State : std::uint8_t {
    Idle,
    Pressed,
    Scrolling,
    Zooming,
  };

  void update(const QTouchEvent& event);
  void finish();

  QTimer* m_longPress;
  State m_state = State::Idle;
  QPointF m_position;
  // The distance of the fingers at the last zoom step.
  qreal m_distance = 0;
};
