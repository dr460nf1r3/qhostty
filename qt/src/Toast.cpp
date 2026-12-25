#include "Toast.h"

#include "OverlayStyle.h"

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
  hide();
  m_timer->setSingleShot(true);
  m_timer->setInterval(displayTime);
  connect(m_timer, &QTimer::timeout, this, [this] { qhostty::fadeOut(this); });
}

void Toast::showMessage(const QString& message) {
  const QWidget* area = parentWidget();
  // Each time, because the color scheme can change.
  qhostty::applyOverlayStyle(this, area->palette());
  setText(message);
  adjustSize();
  move((area->width() - width()) / 2, area->height() - height() - bottomMargin);
  qhostty::fadeIn(this);
  raise();
  m_timer->start();
}
