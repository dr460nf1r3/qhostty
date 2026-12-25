#include "LaunchRequest.h"

#include "DropText.h"

#include <QDir>

#include <algorithm>
#include <array>

namespace {

struct ActionName {
  LaunchRequest::Action action;
  const char* argument;
};

constexpr std::array actionNames = {
    ActionName{LaunchRequest::Action::NewWindow, "+new-window"},
    ActionName{LaunchRequest::Action::NewTab, "+new-tab"},
    ActionName{LaunchRequest::Action::NewSplit, "+new-split"},
    ActionName{LaunchRequest::Action::ToggleQuickTerminal,
               "+toggle-quick-terminal"},
    ActionName{LaunchRequest::Action::Settings, "+settings"},
    ActionName{LaunchRequest::Action::OpenSsh, "+open-ssh"},
};

std::optional<ghostty_action_split_direction_e> splitDirectionFrom(
    const QString& name) {
  if (name == QStringLiteral("right")) {
    return GHOSTTY_SPLIT_DIRECTION_RIGHT;
  }
  if (name == QStringLiteral("down")) {
    return GHOSTTY_SPLIT_DIRECTION_DOWN;
  }
  if (name == QStringLiteral("left")) {
    return GHOSTTY_SPLIT_DIRECTION_LEFT;
  }
  if (name == QStringLiteral("up")) {
    return GHOSTTY_SPLIT_DIRECTION_UP;
  }
  return std::nullopt;
}

}  // namespace

std::optional<LaunchRequest::Action> LaunchRequest::actionFromArgument(
    const QString& argument) {
  const auto* found =
      std::find_if(actionNames.cbegin(), actionNames.cend(),
                   [&argument](const ActionName& name) {
                     return argument == QLatin1StringView(name.argument);
                   });
  return found == actionNames.cend() ? std::nullopt
                                     : std::optional(found->action);
}

QString LaunchRequest::argumentFor(Action action) {
  const auto* found = std::find_if(
      actionNames.cbegin(), actionNames.cend(),
      [action](const ActionName& name) { return name.action == action; });
  Q_ASSERT(found != actionNames.cend());
  return QString::fromLatin1(found->argument);
}

LaunchRequest LaunchRequest::parse(const QStringList& arguments,
                                   const QString& senderDirectory) {
  LaunchRequest result;
  result.workingDirectory = QDir(senderDirectory).absolutePath();
  result.options.directory = result.workingDirectory;
  QStringList commandArguments;

  qsizetype first = 1;
  if (const std::optional<Action> action =
          actionFromArgument(arguments.value(1))) {
    result.action = *action;
    first = 2;
  }
  if (result.action == Action::OpenSsh) {
    result.sshLink = arguments.value(2);
    return result;
  }

  for (qsizetype index = first; index < arguments.size(); ++index) {
    const QString& argument = arguments.at(index);
    if (argument == QStringLiteral("-e") || argument == QStringLiteral("--")) {
      commandArguments = arguments.mid(index + 1);
      break;
    }

    auto takeValue = [&](const QString& name) -> QString {
      const QString prefix = name + u'=';
      if (argument.startsWith(prefix)) {
        return argument.mid(prefix.size());
      }
      if (argument == name && index + 1 < arguments.size()) {
        return arguments.at(++index);
      }
      return {};
    };

    if (result.action == Action::NewSplit) {
      if (const QString value = takeValue(QStringLiteral("--direction"));
          !value.isEmpty()) {
        const auto direction = splitDirectionFrom(value);
        result.valid = result.valid && direction.has_value();
        result.splitDirection = direction.value_or(result.splitDirection);
        continue;
      }
      if (const QString value = takeValue(QStringLiteral("--surface-id"));
          !value.isEmpty()) {
        bool valid = false;
        // As in Ghostty, "0x" starts a hexadecimal number.
        result.surfaceId = value.toULongLong(&valid, 0);
        result.valid = result.valid && valid;
        continue;
      }
    }

    if (const QString value = takeValue(QStringLiteral("--preset"));
        !value.isEmpty()) {
      result.preset = value;
    } else if (const QString value =
                   takeValue(QStringLiteral("--working-directory"));
               !value.isEmpty()) {
      result.choosesDirectory = true;
      if (value == QStringLiteral("home")) {
        result.workingDirectory = QDir::homePath();
      } else if (value == QStringLiteral("inherit")) {
        result.workingDirectory = QDir(senderDirectory).absolutePath();
      } else {
        result.workingDirectory = QDir(senderDirectory).absoluteFilePath(value);
      }
    } else if (const QString value = takeValue(QStringLiteral("--title"));
               !value.isEmpty()) {
      result.title = value;
    } else if (const QString value = takeValue(QStringLiteral("--font-size"));
               !value.isEmpty()) {
      bool valid = false;
      const float fontSize = value.toFloat(&valid);
      if (valid && fontSize > 0) {
        result.fontSize = fontSize;
      }
    } else if (const QString value = takeValue(QStringLiteral("--command"));
               !value.isEmpty()) {
      result.command = value;
    } else if (const QString value =
                   takeValue(QStringLiteral("--initial-command"));
               !value.isEmpty()) {
      // Ghostty runs it only in the first terminal of the process.
      result.command = value;
    } else if (const QString value =
                   takeValue(QStringLiteral("--initial-input"));
               !value.isEmpty()) {
      result.initialInput = value;
    } else if (argument == QStringLiteral("--wait-after-command")) {
      result.waitAfterCommand = true;
    } else if (argument.startsWith(QStringLiteral("--"))) {
      result.options.options.append(argument);
    }
  }

  if (!commandArguments.isEmpty()) {
    QStringList quoted;
    quoted.reserve(commandArguments.size());
    for (const QString& argument : commandArguments) {
      quoted.append(ghosttyShellQuote(argument));
    }
    result.command = quoted.join(u' ');
    result.waitAfterCommand = true;
  }
  return result;
}
