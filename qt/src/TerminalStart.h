#pragma once

#include "OwnConfig.h"

#include <QString>

#include <ghostty.h>

class TerminalWidget;

namespace qhostty {

// The directory, or the home directory if it does not exist any more. An empty
// directory stays empty.
[[nodiscard]] QString existingDirectory(const QString& directory);

// What a new terminal starts. An empty field means the configured default.
struct TerminalStart {
  // What a new terminal gets from an existing one. Without a source, only the
  // context is set.
  [[nodiscard]] static TerminalStart inheriting(
      const TerminalWidget* source,
      ghostty_surface_context_e context);
  // The fields that the other start sets replace those of this one. The
  // context stays.
  [[nodiscard]] TerminalStart overriddenBy(const TerminalStart& other) const;

  QString directory = {};
  // Runs instead of the shell.
  QString command = {};
  QString initialInput = {};
  // 0 means the configured size.
  float fontSize = 0;
  bool waitAfterCommand = false;
  // If set, the terminal closes after a command without an error, and the
  // window shows this text. After an error, it stays open.
  QString successText = {};
  ghostty_surface_context_e context = GHOSTTY_SURFACE_CONTEXT_WINDOW;
  OwnConfigPointer ownConfig = nullptr;
};

}  // namespace qhostty
