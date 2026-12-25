#pragma once

#include "DesktopConfig.h"

#include <QStringList>

#include <ghostty_ext.h>

#include <memory>
#include <type_traits>

// Owns a Ghostty configuration. See ConfigReader.h for the values.
class GhosttyConfig final {
 public:
  GhosttyConfig() = default;

  // The files of the user and the command line. Null on failure. The options
  // win over them, and their relative paths start from the directory.
  [[nodiscard]] static GhosttyConfig load(
      const qhostty::DesktopConfig& desktop = {},
      const QStringList& options = {},
      const QString& directory = {});
  // Only this file and its includes.
  [[nodiscard]] static GhosttyConfig loadFile(const QString& path);
  [[nodiscard]] static GhosttyConfig clone(ghostty_config_t config);

  explicit operator bool() const { return m_handle != nullptr; }
  [[nodiscard]] ghostty_config_t handle() const { return m_handle.get(); }
  // The errors in the configuration.
  [[nodiscard]] QStringList diagnostics() const;

 private:
  struct Free {
    void operator()(ghostty_config_t config) const {
      ghostty_config_free(config);
    }
  };

  explicit GhosttyConfig(ghostty_config_t config) : m_handle(config) {}

  std::unique_ptr<std::remove_pointer_t<ghostty_config_t>, Free> m_handle;
};
