#include "CellGrid.h"

#include <cmath>

namespace qhostty {

std::optional<CellGrid> CellGrid::of(ghostty_surface_t surface, qreal scale) {
  if (surface == nullptr) {
    return std::nullopt;
  }
  const ghostty_surface_size_s size = ghostty_surface_size(surface);
  if (size.columns == 0 || size.cell_width_px == 0 ||
      size.cell_height_px == 0) {
    return std::nullopt;
  }
  const double cellWidth = size.cell_width_px / scale;
  const double cellHeight = size.cell_height_px / scale;
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
  ghostty_surface_ime_point(surface, &x, &y, &width, &height);
  // The cursor gives the padding while it is smaller than a cell.
  return CellGrid{
      .cellWidth = cellWidth,
      .cellHeight = cellHeight,
      .left = std::fmod(x - cellWidth / 2, cellWidth),
      .top = std::fmod(y, cellHeight),
      .columns = size.columns,
      .cursor = {x, y},
  };
}

}  // namespace qhostty
