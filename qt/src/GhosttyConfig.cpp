#include "GhosttyConfig.h"

#include <QDebug>
#include <QTemporaryFile>

namespace {

// Ghostty reads configuration only from files.
void loadText(ghostty_config_t config, const QByteArray& text) {
  if (text.isEmpty()) {
    return;
  }
  QTemporaryFile file;
  if (!file.open() || file.write(text) != text.size() || !file.flush()) {
    qWarning() << "Cannot write a temporary configuration file:"
               << file.errorString();
    return;
  }
  ghostty_config_load_file(config, file.fileName().toUtf8().constData());
}

}  // namespace

GhosttyConfig GhosttyConfig::load(const qhostty::DesktopConfig& desktop) {
  GhosttyConfig config(ghostty_config_new());
  if (!config) {
    return config;
  }
  loadText(config.handle(), desktop.defaults);
  ghostty_config_load_default_files(config.handle());
  ghostty_config_load_cli_args(config.handle());
  ghostty_config_load_recursive_files(config.handle());
  if (!desktop.fontFamily.isEmpty() &&
      !ghostty_config_has_font_family(config.handle())) {
    loadText(config.handle(), "font-family = \"" + desktop.fontFamily + "\"\n");
  }
  loadText(config.handle(), desktop.overrides);
  ghostty_config_finalize(config.handle());
  return config;
}

GhosttyConfig GhosttyConfig::loadFile(const QString& path) {
  GhosttyConfig config(ghostty_config_new());
  if (config) {
    ghostty_config_load_file(config.handle(), path.toUtf8().constData());
    ghostty_config_finalize(config.handle());
  }
  return config;
}

GhosttyConfig GhosttyConfig::clone(ghostty_config_t config) {
  return GhosttyConfig(config == nullptr ? nullptr
                                         : ghostty_config_clone(config));
}

QStringList GhosttyConfig::diagnostics() const {
  QStringList messages;
  const uint32_t count =
      m_handle == nullptr ? 0 : ghostty_config_diagnostics_count(handle());
  for (uint32_t index = 0; index < count; ++index) {
    messages.append(QString::fromUtf8(
        ghostty_config_get_diagnostic(handle(), index).message));
  }
  return messages;
}
