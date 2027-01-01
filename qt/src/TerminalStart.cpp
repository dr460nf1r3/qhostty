#include "TerminalStart.h"

#include "TerminalWidget.h"

#include <QDir>
#include <QFileInfo>

namespace qhostty {

QString existingDirectory(const QString& directory) {
  return directory.isEmpty() || QFileInfo(directory).isDir() ? directory
                                                             : QDir::homePath();
}

TerminalStart TerminalStart::inheriting(const TerminalWidget* source,
                                        ghostty_surface_context_e context) {
  TerminalStart start{.context = context};
  if (source == nullptr) {
    return start;
  }
  start.ownConfig = source->ownConfig();
  const ghostty_surface_t surface = source->surface();
  if (surface == nullptr) {
    return start;
  }
  const ConfigScope scope(ghostty_surface_app(surface), start.ownConfig);
  ghostty_surface_config_s config =
      ghostty_surface_inherited_config(surface, context);
  // Otherwise Ghostty uses the directory in which the application started.
  start.directory =
      existingDirectory(QString::fromUtf8(config.working_directory));
  start.fontSize = config.font_size;
  ghostty_surface_free_inherited_config(surface, &config);
  return start;
}

TerminalStart TerminalStart::overriddenBy(const TerminalStart& other) const {
  TerminalStart result = *this;
  if (!other.directory.isEmpty()) {
    result.directory = other.directory;
  }
  if (!other.command.isEmpty()) {
    result.command = other.command;
  }
  if (!other.initialInput.isEmpty()) {
    result.initialInput = other.initialInput;
  }
  if (other.fontSize > 0) {
    result.fontSize = other.fontSize;
  }
  if (other.waitAfterCommand) {
    result.waitAfterCommand = true;
  }
  if (!other.successText.isEmpty()) {
    result.successText = other.successText;
  }
  if (other.ownConfig != nullptr) {
    result.ownConfig = other.ownConfig;
  }
  return result;
}

}  // namespace qhostty
