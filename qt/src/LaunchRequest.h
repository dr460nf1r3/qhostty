#pragma once

#include "OwnConfig.h"

#include <QString>
#include <QStringList>

#include <ghostty.h>

#include <cstdint>
#include <optional>

// What a command line, another process or D-Bus asks the running instance
// to do.
struct LaunchRequest {
  enum class Action : std::uint8_t {
    NewWindow,
    NewTab,
    NewSplit,
    ToggleQuickTerminal,
    Settings,
    OpenSsh,
  };

  // The first argument is the program, and the second can be an action.
  [[nodiscard]] static LaunchRequest parse(const QStringList& arguments,
                                           const QString& senderDirectory);
  // From and to an argument such as "+new-window".
  [[nodiscard]] static std::optional<Action> actionFromArgument(
      const QString& argument);
  [[nodiscard]] static QString argumentFor(Action action);

  Action action = Action::NewWindow;
  // The name of the preset. The other options have priority over it.
  QString preset;
  QString workingDirectory;
  // False if the working directory is only that of the sender.
  bool choosesDirectory = false;
  QString command;
  QString initialInput;
  QString title;
  QString sshLink;
  // 0 means the configured size.
  float fontSize = 0;
  bool waitAfterCommand = false;
  // All other options, for the configuration of the new terminal.
  qhostty::ConfigOptions options;

  // For a new split: the GHOSTTY_SURFACE_ID of the terminal to split, or 0
  // for the active terminal.
  quint64 surfaceId = 0;
  ghostty_action_split_direction_e splitDirection =
      GHOSTTY_SPLIT_DIRECTION_RIGHT;
  // False if an argument of the new split is wrong.
  bool valid = true;
};
