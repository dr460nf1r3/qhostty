#pragma once

#include <QObject>

#include <chrono>

class QTimer;

// Counts quit-after-last-window-closed-delay, which can be longer than a
// QTimer.
class QuitTimer final : public QObject {
  Q_OBJECT

 public:
  explicit QuitTimer(QObject* parent = nullptr);

  void start(std::chrono::nanoseconds delay);
  void stop();

 signals:
  void expired();

 private:
  void next();

  QTimer* m_timer;
  std::chrono::milliseconds m_remaining = std::chrono::milliseconds::zero();
};
