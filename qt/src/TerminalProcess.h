#pragma once

#include <QString>

#include <ghostty.h>

namespace qhostty {

// The process ID of the shell in the terminal, or 0 if it is not known.
[[nodiscard]] int shellPid(ghostty_surface_t surface);

// The process ID of the command that runs in the shell, or -1 if only the
// shell runs.
[[nodiscard]] int commandPid(ghostty_surface_t surface);

[[nodiscard]] QString processName(int pid);

// The folder of the shell. Also right without the shell integration.
[[nodiscard]] QString shellDirectory(ghostty_surface_t surface);

}  // namespace qhostty
