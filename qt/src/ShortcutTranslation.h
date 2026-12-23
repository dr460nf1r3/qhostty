#pragma once

#include <QKeySequence>
#include <QString>

#include <ghostty.h>

namespace qhostty {

// Empty if Qt has no key for the trigger.
[[nodiscard]] QKeySequence shortcutForTrigger(ghostty_input_trigger_s trigger);

// The trigger in the format of the XDG GlobalShortcuts portal, for example
// "SHIFT+CTRL+g". Empty if the key has no keysym.
[[nodiscard]] QString portalTrigger(ghostty_input_trigger_s trigger);

}  // namespace qhostty
