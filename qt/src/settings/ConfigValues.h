#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <functional>
#include <optional>

class QObject;

namespace qhostty {

// Config values by key, in config file syntax. Repeatable keys have one
// entry per line, for example one per keybind.
using ConfigValues = QHash<QString, QStringList>;

// Parses "key = value" lines as +show-config prints them.
[[nodiscard]] ConfigValues parseConfigValues(const QByteArray& text);

enum class ValueSource : std::uint8_t {
  // The values of Ghostty without a configuration.
  Defaults,
  // The values with all files of the user.
  Current,
};

// Runs this executable with a Ghostty command and calls done with the
// output, or with nothing on failure. It does not call done after the
// context is gone.
void runGhosttyCommand(const QStringList& arguments,
                       QObject* context,
                       std::function<void(std::optional<QByteArray>)> done);

// Ghostty itself prints the values, so they always match the version.
void loadConfigValues(ValueSource source,
                      QObject* context,
                      std::function<void(std::optional<ConfigValues>)> done);

}  // namespace qhostty
