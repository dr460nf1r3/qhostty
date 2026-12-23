#pragma once

#include <QString>

#include <ghostty_ext.h>

namespace qhostty {

// The text that the terminal shows now, with one line per row.
[[nodiscard]] QString viewportText(ghostty_surface_t surface);

// The offset in the viewport text of a cell, or -1 if the cell is empty.
[[nodiscard]] qsizetype viewportOffset(ghostty_surface_t surface,
                                       uint32_t column,
                                       uint32_t row);

// The selected text, or an empty string.
[[nodiscard]] QString selectionText(ghostty_surface_t surface);

}  // namespace qhostty
