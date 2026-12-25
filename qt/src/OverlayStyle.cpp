#include "OverlayStyle.h"

#include <QColor>
#include <QGraphicsOpacityEffect>
#include <QPalette>
#include <QPointer>
#include <QPropertyAnimation>
#include <QStyle>
#include <QWidget>

#include <algorithm>

namespace qhostty {
namespace {

constexpr int longestFade = 150;

QColor borderColor(const QPalette& palette) {
  constexpr float textShare = 0.25F;
  const QColor window = palette.color(QPalette::Window);
  const QColor text = palette.color(QPalette::WindowText);
  const auto mix = [](float from, float to) {
    return from + ((to - from) * textShare);
  };
  return QColor::fromRgbF(mix(window.redF(), text.redF()),
                          mix(window.greenF(), text.greenF()),
                          mix(window.blueF(), text.blueF()));
}

void fade(QWidget* widget, qreal end) {
  const auto* running =
      qobject_cast<QGraphicsOpacityEffect*>(widget->graphicsEffect());
  const qreal start =
      running != nullptr ? running->opacity() : (widget->isHidden() ? 0 : 1);
  // Zero if animations are off in the desktop settings.
  const int duration =
      (std::min)(widget->style()->styleHint(
                     QStyle::SH_Widget_Animation_Duration, nullptr, widget),
                 longestFade);
  if (duration <= 0 || start == end) {
    widget->setGraphicsEffect(nullptr);
    widget->setVisible(end > 0);
    return;
  }

  auto* effect = new QGraphicsOpacityEffect(widget);
  effect->setOpacity(start);
  // Deletes the effect of a fade that still runs.
  widget->setGraphicsEffect(effect);
  widget->show();
  auto* animation = new QPropertyAnimation(effect, "opacity", effect);
  animation->setDuration(duration);
  animation->setStartValue(start);
  animation->setEndValue(end);
  // Queued, because the effect owns the animation.
  QObject::connect(
      animation, &QPropertyAnimation::finished, widget,
      [widget, end, effect = QPointer(effect)] {
        if (effect == nullptr) {
          return;
        }
        widget->setVisible(end > 0);
        widget->setGraphicsEffect(nullptr);
      },
      Qt::QueuedConnection);
  animation->start();
}

}  // namespace

void applyOverlayStyle(QWidget* widget, const QPalette& palette) {
  widget->setStyleSheet(
      QStringLiteral("#%1 { background: %2; color: %3; "
                     "border: 1px solid %4; border-radius: 6px; "
                     "padding: 4px 10px; }")
          .arg(widget->objectName(), palette.color(QPalette::Window).name(),
               palette.color(QPalette::WindowText).name(),
               borderColor(palette).name()));
}

void fadeIn(QWidget* widget) {
  fade(widget, 1);
}

void fadeOut(QWidget* widget) {
  fade(widget, 0);
}

}  // namespace qhostty
