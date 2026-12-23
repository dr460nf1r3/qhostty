#pragma once

#include <QList>
#include <QPoint>

#include <ghostty_ext.h>

namespace qhostty {

// The index of the nearest pane in the direction, or -1.
[[nodiscard]] int directionalNeighbor(const QList<QPoint>& centers,
                        int current,
                        ghostty_action_goto_split_e direction);

// Moves the edge of the pane at the index. False if there is no other pane or
// no space.
[[nodiscard]] bool resizeAdjacent(QList<int>& sizes,
                                  int index,
                                  ghostty_action_resize_split_direction_e direction,
                                  int amount);

}  // namespace qhostty
