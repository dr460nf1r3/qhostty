#pragma once

#include <QByteArrayView>
#include <QColor>

#include <cstring>
#include <optional>

#include <ghostty_ext.h>

// Typed reads of a Ghostty configuration. A null configuration has no values.
namespace qhostty {

// T must be the C type of the option, see ghostty_config_get.
template <typename T>
[[nodiscard]] std::optional<T> configValue(ghostty_config_t config,
                                           const char* key) {
  T value = {};
  if (config == nullptr ||
      !ghostty_config_get(config, &value, key, std::strlen(key))) {
    return std::nullopt;
  }
  return value;
}

// A text or the name of an enum value. Null if it is not set. Valid as long
// as the configuration.
[[nodiscard]] inline QByteArrayView configText(ghostty_config_t config,
                                               const char* key) {
  return {configValue<const char*>(config, key).value_or(nullptr)};
}

[[nodiscard]] inline std::optional<QColor> configColor(ghostty_config_t config,
                                                       const char* key) {
  const auto color = configValue<ghostty_config_color_s>(config, key);
  return color ? std::optional(QColor(color->r, color->g, color->b))
               : std::nullopt;
}

}  // namespace qhostty
