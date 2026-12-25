#pragma once

#include <QKeySequence>
#include <QString>

#include <ghostty_ext.h>

namespace qhostty {

// Empty if Qt has no key for the trigger.
[[nodiscard]] QKeySequence shortcutForTrigger(ghostty_input_trigger_s trigger);

// The keybind of a Ghostty action such as "new_tab", to show it as text. Empty
// if it has none.
[[nodiscard]] QKeySequence shortcutForAction(ghostty_config_t config,
                                             const QString& action);

// The trigger in the format of the XDG GlobalShortcuts portal, for example
// "SHIFT+CTRL+g". Empty if the key has no keysym.
[[nodiscard]] QString portalTrigger(ghostty_input_trigger_s trigger);

}  // namespace qhostty
