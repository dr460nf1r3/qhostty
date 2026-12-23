#include "CommandNotification.h"

#include <QCoreApplication>

namespace qhostty {

namespace {

QString label(const char* text) {
  return QCoreApplication::translate("CommandNotification", text);
}

QString elapsedText(uint64_t nanoseconds) {
  constexpr double second = 1.0e9;
  constexpr double minute = 60 * second;
  constexpr double hour = 60 * minute;
  constexpr double millisecond = 1.0e6;
  const auto duration = static_cast<double>(nanoseconds);
  if (duration >= hour) {
    return label(QT_TRANSLATE_NOOP("CommandNotification", "%1 h"))
        .arg(duration / hour, 0, 'f', 1);
  }
  if (duration >= minute) {
    return label(QT_TRANSLATE_NOOP("CommandNotification", "%1 min"))
        .arg(duration / minute, 0, 'f', 1);
  }
  if (duration >= second) {
    return label(QT_TRANSLATE_NOOP("CommandNotification", "%1 s"))
        .arg(duration / second, 0, 'f', 1);
  }
  return label(QT_TRANSLATE_NOOP("CommandNotification", "%1 ms"))
      .arg(duration / millisecond, 0, 'f', 0);
}

}  // namespace

QString commandTitle(const ghostty_action_command_finished_s& command) {
  // Negative means that the shell did not report the code.
  if (command.exit_code < 0) {
    return label(QT_TRANSLATE_NOOP("CommandNotification", "Command Finished"));
  }
  return command.exit_code == 0 ? label(QT_TRANSLATE_NOOP("CommandNotification",
                                                          "Command Succeeded"))
                                : label(QT_TRANSLATE_NOOP("CommandNotification",
                                                          "Command Failed"));
}

QString commandBody(const ghostty_action_command_finished_s& command) {
  const QString elapsed = elapsedText(command.duration);
  if (command.exit_code < 0) {
    return label(QT_TRANSLATE_NOOP("CommandNotification", "Command took %1."))
        .arg(elapsed);
  }
  return label(QT_TRANSLATE_NOOP("CommandNotification",
                                 "Command took %1 and exited with code %2."))
      .arg(elapsed)
      .arg(command.exit_code);
}

}  // namespace qhostty
