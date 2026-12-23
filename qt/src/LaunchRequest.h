#pragma once

#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

// What a command line, another process or D-Bus asks the running instance
// to do.
struct LaunchRequest {
  enum class Action : std::uint8_t {
    NewWindow,
    NewTab,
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
  QString workingDirectory;
  QString command;
  QString initialInput;
  QString title;
  QString sshLink;
  // 0 means the configured size.
  float fontSize = 0;
  bool waitAfterCommand = false;
};
