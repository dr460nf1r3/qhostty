#pragma once

#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace qhostty {

struct CommandOption {
  // Without the dashes. A short option has one letter.
  QString name;
  // Empty if the option has none.
  QString value;

  bool operator==(const CommandOption&) const = default;
};

// The options in the command line of a program, up to its first operand.
struct CommandOptions {
  QList<CommandOption> options;
  // The index of the first operand. The size of the arguments without one.
  qsizetype operand = 0;

  // The value of the last option with this name, or empty.
  [[nodiscard]] QString value(QStringView name) const;
};

// Reads the arguments from the start index, as getopt does. The program tells
// which options have a value: the letters, and the long names.
[[nodiscard]] CommandOptions readOptions(
    const QStringList& arguments,
    qsizetype start,
    QLatin1StringView lettersWithValue,
    const QList<QLatin1StringView>& namesWithValue = {});

}  // namespace qhostty
