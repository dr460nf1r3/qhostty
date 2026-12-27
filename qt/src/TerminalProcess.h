#pragma once

#include "SshLink.h"
#include "TabColorRules.h"

#include <QString>

#include <optional>

#include <ghostty.h>

namespace qhostty {

// The process ID of the shell in the terminal, or 0 if it is not known.
[[nodiscard]] int shellPid(ghostty_surface_t surface);

// The process ID of the command that runs in the shell. Nothing if only the
// shell runs, or if the processes are not known.
[[nodiscard]] std::optional<int> commandPid(ghostty_surface_t surface);

// True if the shell waits for a command. False if that is not known.
[[nodiscard]] bool isShellIdle(ghostty_surface_t surface);

[[nodiscard]] QString processName(int pid);

// The command line that runs in the shell, quoted for a shell. Empty if only
// the shell runs.
[[nodiscard]] QString runningCommand(ghostty_surface_t surface);

// The connection, if the program in the foreground is ssh.
[[nodiscard]] std::optional<SshLink> foregroundSsh(ghostty_surface_t surface);

// Where the program in the foreground runs. The directory is empty.
[[nodiscard]] TabPlace foregroundPlace(ghostty_surface_t surface);

// The folder of the shell. Also right without the shell integration.
[[nodiscard]] QString shellDirectory(ghostty_surface_t surface);

}  // namespace qhostty
