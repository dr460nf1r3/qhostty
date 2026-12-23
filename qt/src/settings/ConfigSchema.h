#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

namespace qhostty {

enum class OptionKind : std::uint8_t {
  // All types without a kind of their own.
  Text,
  Bool,
  Int,
  Float,
  Enum,
  Flags,
  String,
  Color,
  Duration,
  Path,
  Theme,
  Palette,
  Keybind,
};

// One Ghostty configuration option, from config-schema.json. The build
// generates that file from Config.zig, see src/qhostty_schema.zig.
struct ConfigOption {
  QString key;
  OptionKind kind = OptionKind::Text;
  // The Zig type name, for example "BellFeatures".
  QString type;
  bool optional = false;
  bool repeatable = false;
  std::optional<double> minimum = std::nullopt;
  std::optional<double> maximum = std::nullopt;
  // Enum values or flag names.
  QStringList values;
  QString docs;
};

// Loads the options from the given JSON file. Returns an empty list if the
// file is missing or not valid.
[[nodiscard]] QList<ConfigOption> loadConfigSchema(
    const QString& path = QStringLiteral(":/settings/config-schema.json"));

// Name lists of the schema: "actions" for keybind actions, "keys" for key
// names.
[[nodiscard]] QStringList loadSchemaNames(
    const QString& list,
    const QString& path = QStringLiteral(":/settings/config-schema.json"));

}  // namespace qhostty
