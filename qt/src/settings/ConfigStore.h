#pragma once

#include "settings/ConfigFile.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace qhostty {

// Reads and writes the config file of the user. It never replaces a file
// that it cannot read, or changes that it does not know.
class ConfigStore final {
 public:
  struct Diagnostic {
    // Empty if the error has no key.
    QString key;
    QString message;
  };

  // The new values by key. No value removes the key, so that the default
  // applies.
  using Changes = QHash<QString, std::optional<QStringList>>;

  explicit ConfigStore(QString path) : m_path(std::move(path)) {}

  // The file that Ghostty opens for editing.
  [[nodiscard]] static QString defaultPath();

  [[nodiscard]] const QString& path() const { return m_path; }
  // The problem of the last call that failed, for the user.
  [[nodiscard]] const QString& errorString() const { return m_error; }
  // The settings that the last save refused.
  [[nodiscard]] const QList<Diagnostic>& diagnostics() const {
    return m_diagnostics;
  }

  // A missing file is empty, and not an error.
  [[nodiscard]] bool load();
  [[nodiscard]] const ConfigFile& file() const { return m_file; }
  [[nodiscard]] bool save(const Changes& changes);

 private:
  [[nodiscard]] std::optional<ConfigFile> read();
  [[nodiscard]] bool validate(const QString& text);

  QString m_path;
  QString m_error;
  QList<Diagnostic> m_diagnostics;
  ConfigFile m_file;
};

}  // namespace qhostty
