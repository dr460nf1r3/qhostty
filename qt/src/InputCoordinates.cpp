#include "InputCoordinates.h"

#include <QWheelEvent>

GhosttyScroll ghosttyScroll(QPoint pixelDelta,
                            QPoint angleDelta,
                            qreal devicePixelRatio) {
  Q_ASSERT(devicePixelRatio > 0);
  if (!pixelDelta.isNull()) {
    // GTK Ghostty multiplies touchpad scrolling by 10 as well.
    constexpr qreal touchpadMultiplier = 10.0;
    return {QPointF(pixelDelta) * devicePixelRatio * touchpadMultiplier, true};
  }
  return {QPointF(angleDelta) / QWheelEvent::DefaultDeltasPerStep *
              devicePixelRatio,
          false};
}
