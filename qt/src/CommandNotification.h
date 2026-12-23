#pragma once

#include <QString>

#include <ghostty_ext.h>

namespace qhostty {

// The texts of the notification for a finished command.
[[nodiscard]] QString commandTitle(
    const ghostty_action_command_finished_s& command);
[[nodiscard]] QString commandBody(
    const ghostty_action_command_finished_s& command);

}  // namespace qhostty
