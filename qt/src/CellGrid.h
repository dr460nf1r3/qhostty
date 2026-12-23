#pragma once

#include <QPointF>

#include <ghostty_ext.h>

#include <optional>

namespace qhostty {

// The cell grid of a terminal, in logical pixels.
struct CellGrid {
  [[nodiscard]] static std::optional<CellGrid> of(ghostty_surface_t surface,
                                                  qreal scale);

  double cellWidth;
  double cellHeight;
  double left;
  double top;
  int columns;
  // The middle of the cursor cell in x, and its bottom in y.
  QPointF cursor;
};

}  // namespace qhostty
