#pragma once

#include "GhosttyConfig.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <utility>

namespace qhostty {

// Ghostty options from a command line, such as "--theme=Nord".
struct ConfigOptions {
  // Relative paths in the options start here.
  QString directory;
  QStringList options;

  [[nodiscard]] QJsonObject toJson() const;
  [[nodiscard]] static ConfigOptions fromJson(const QJsonObject& state);
};

// The configuration of the terminals that have options of their own. It has
// the files of the user, so a reload loads it again. Load it with
// GhosttyApp::loadOwnConfig.
class OwnConfig final {
 public:
  explicit OwnConfig(ConfigOptions options) : m_options(std::move(options)) {}

  [[nodiscard]] const ConfigOptions& options() const { return m_options; }
  // False on failure. The old configuration then stays.
  bool load(const DesktopConfig& desktop, bool opaque);
  [[nodiscard]] ghostty_config_t handle() const { return m_config.handle(); }
  // The same without transparency, if it was loaded, for the terminals.
  [[nodiscard]] ghostty_config_t surfaceHandle() const {
    return m_opaque ? m_opaque.handle() : m_config.handle();
  }
  [[nodiscard]] QStringList diagnostics() const {
    return m_config.diagnostics();
  }

 private:
  ConfigOptions m_options;
  GhosttyConfig m_config;
  GhosttyConfig m_opaque;
};

// Null means the configuration of the app.
using OwnConfigPointer = std::shared_ptr<OwnConfig>;

// New surfaces of the app get this configuration while the scope exists.
class ConfigScope final {
 public:
  ConfigScope(ghostty_app_t app, OwnConfigPointer config)
      : m_app(app), m_config(std::move(config)) {
    swap();
  }
  ~ConfigScope() { swap(); }
  Q_DISABLE_COPY_MOVE(ConfigScope)

 private:
  void swap() const {
    if (m_config != nullptr) {
      ghostty_app_swap_config(m_app, m_config->handle());
    }
  }

  ghostty_app_t m_app;
  OwnConfigPointer m_config;
};

}  // namespace qhostty
