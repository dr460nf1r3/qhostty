#pragma once

#include <QLabel>

class QTimer;

// A short message at the bottom of its parent.
class Toast final : public QLabel {
  Q_OBJECT

 public:
  explicit Toast(QWidget* parent);

  void showMessage(const QString& message);

 private:
  QTimer* m_timer;
};
