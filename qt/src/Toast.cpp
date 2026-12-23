#include "Toast.h"

#include <QTimer>

#include <chrono>

namespace {
using namespace std::chrono_literals;

constexpr auto displayTime = 3s;
constexpr int bottomMargin = 24;
}  // namespace

Toast::Toast(QWidget* parent) : QLabel(parent), m_timer(new QTimer(this)) {
  setObjectName(QStringLiteral("qhostty-toast"));
  setAttribute(Qt::WA_TransparentForMouseEvents, true);
  setTextFormat(Qt::PlainText);
  setStyleSheet(QStringLiteral(
      "#qhostty-toast { background: rgba(32, 32, 32, 220); color: white; "
      "border-radius: 8px; padding: 8px 16px; }"));
  hide();
  m_timer->setSingleShot(true);
  m_timer->setInterval(displayTime);
  connect(m_timer, &QTimer::timeout, this, &QWidget::hide);
}

void Toast::showMessage(const QString& message) {
  setText(message);
  adjustSize();
  const QWidget* area = parentWidget();
  move((area->width() - width()) / 2,
       area->height() - height() - bottomMargin);
  show();
  raise();
  m_timer->start();
}
