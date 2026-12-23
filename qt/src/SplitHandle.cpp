#include "SplitHandle.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QVariantAnimation>

#include <algorithm>

namespace {
constexpr QSize handleSize(40, 14);
constexpr int cornerRadius = 6;
constexpr int longestFade = 100;
constexpr QColor background(32, 32, 32, 160);
constexpr QColor foreground(255, 255, 255, 200);
}  // namespace

SplitHandle::SplitHandle(QWidget* parent)
    : QWidget(parent), m_fade(new QVariantAnimation(this)) {
  setObjectName(QStringLiteral("qhostty-drag-handle"));
  setCursor(Qt::OpenHandCursor);
  setToolTip(tr("Drag to move this split"));
  connect(m_fade, &QVariantAnimation::valueChanged, this,
          [this](const QVariant& value) { setOpacity(value.toReal()); });
}

QSize SplitHandle::sizeHint() const {
  return handleSize;
}

void SplitHandle::enterEvent(QEnterEvent* event) {
  QWidget::enterEvent(event);
  fadeTo(1);
}

void SplitHandle::leaveEvent(QEvent* event) {
  QWidget::leaveEvent(event);
  fadeTo(0);
}

void SplitHandle::hideEvent(QHideEvent* event) {
  QWidget::hideEvent(event);
  m_fade->stop();
  setOpacity(0);
}

void SplitHandle::mousePressEvent(QMouseEvent* event) {
  m_dragStart = event->position().toPoint();
  event->setAccepted(event->button() == Qt::LeftButton);
}

void SplitHandle::mouseMoveEvent(QMouseEvent* event) {
  const QPoint distance = event->position().toPoint() - m_dragStart;
  if (event->buttons().testFlag(Qt::LeftButton) &&
      distance.manhattanLength() >= QApplication::startDragDistance()) {
    emit dragStarted();
  }
}

void SplitHandle::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setOpacity(m_opacity);
  painter.setPen(Qt::NoPen);
  painter.setBrush(background);
  // The top corners are outside of the widget.
  painter.drawRoundedRect(rect().adjusted(0, -cornerRadius, 0, 0), cornerRadius,
                          cornerRadius);
  painter.setPen(foreground);
  painter.drawText(rect(), Qt::AlignCenter,
                   QStringLiteral("\u2022\u2022\u2022"));
}

void SplitHandle::fadeTo(qreal opacity) {
  m_fade->stop();
  // Zero if animations are off in the desktop settings.
  const int duration = (std::min)(
      style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this),
      longestFade);
  if (duration <= 0) {
    setOpacity(opacity);
    return;
  }
  m_fade->setDuration(duration);
  m_fade->setStartValue(m_opacity);
  m_fade->setEndValue(opacity);
  m_fade->start();
}

void SplitHandle::setOpacity(qreal opacity) {
  m_opacity = opacity;
  update();
}
