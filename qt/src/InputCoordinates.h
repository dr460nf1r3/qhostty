#pragma once

#include <QPoint>
#include <QPointF>

// QMouseEvent positions use logical widget coordinates. The embedded Ghostty
// runtime applies the surface content scale, so the host must not scale again.
[[nodiscard]] QPointF ghosttySurfaceMousePosition(
    const QPointF& logicalPosition,
    qreal devicePixelRatio);

struct GhosttyScroll {
  QPointF delta;
  bool precise = false;
};

// The scroll amount for ghostty_surface_mouse_scroll, at the same speed as
// in GTK Ghostty. It is in device pixels when precise, else in wheel ticks.
[[nodiscard]] GhosttyScroll ghosttyScroll(QPoint pixelDelta,
                                          QPoint angleDelta,
                                          qreal devicePixelRatio);
