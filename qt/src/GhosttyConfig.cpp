#include "GhosttyConfig.h"

#include <QDebug>
#include <QDir>
#include <QTemporaryFile>

#include <algorithm>
#include <vector>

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

bool hasOption(const QStringList& options, const QString& name) {
  return std::any_of(
      options.cbegin(), options.cend(),
      [prefix = QStringLiteral("--") + name + u'='](const QString& option) {
        return option.startsWith(prefix);
      });
}

void loadOptions(ghostty_config_t config,
                 const QStringList& options,
                 const QString& directory) {
  QList<QByteArray> texts;
  std::vector<const char*> pointers;
  texts.reserve(options.size());
  pointers.reserve(static_cast<size_t>(options.size()));
  for (const QString& option : options) {
    pointers.push_back(texts.emplace_back(option.toUtf8()).constData());
  }
  const QByteArray path =
      QDir(directory).absoluteFilePath(QStringLiteral("options")).toUtf8();
  ghostty_config_load_options(config, path.constData(), pointers.data(),
                              pointers.size());
}

}  // namespace

GhosttyConfig GhosttyConfig::load(const qhostty::DesktopConfig& desktop,
                                  const QStringList& options,
                                  const QString& directory) {
  GhosttyConfig config(ghostty_config_new());
  if (!config) {
    return config;
  }
  loadText(config.handle(), desktop.defaults);
  if (!options.contains(QStringLiteral("--config-default-files=false"))) {
    ghostty_config_load_default_files(config.handle());
  }
  ghostty_config_load_cli_args(config.handle());
  ghostty_config_load_recursive_files(config.handle());
  if (!desktop.fontFamily.isEmpty() &&
      !ghostty_config_has_font_family(config.handle())) {
    loadText(config.handle(), "font-family = \"" + desktop.fontFamily + "\"\n");
  }
  // A theme in the options replaces the colors of the desktop.
  if (!hasOption(options, QStringLiteral("theme"))) {
    loadText(config.handle(), desktop.overrides);
  }
  if (!options.isEmpty()) {
    loadOptions(config.handle(), options, directory);
    if (hasOption(options, QStringLiteral("config-file"))) {
      ghostty_config_load_recursive_files(config.handle());
    }
  }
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
