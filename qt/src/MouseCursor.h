#pragma once

#include <Qt>

#include <ghostty_ext.h>

namespace qhostty {

[[nodiscard]] Qt::CursorShape cursorShape(ghostty_action_mouse_shape_e shape);

}  // namespace qhostty
