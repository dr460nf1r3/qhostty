#include "settings/ConfigStore.h"

#include "GhosttyConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTemporaryFile>

#include <ghostty_ext.h>

#include <utility>

namespace qhostty {

namespace {

QString label(const char* text) {
  return QCoreApplication::translate("ConfigStore", text);
}

// Messages look like "path:line:key: message".
ConfigStore::Diagnostic parseDiagnostic(const QString& text) {
  const qsizetype keyStart = text.indexOf(u':') + 1;
  const qsizetype keyEnd = text.indexOf(u':', keyStart);
  if (keyStart == 0 || keyEnd < 0) {
    return {{}, text};
  }
  return {text.mid(keyStart, keyEnd - keyStart).trimmed(),
          text.mid(keyEnd + 1).trimmed()};
}

}  // namespace

QString ConfigStore::defaultPath() {
  const ghostty_string_s path = ghostty_config_open_path();
  const QString result =
      QString::fromUtf8(path.ptr, static_cast<qsizetype>(path.len));
  ghostty_string_free(path);
  return result;
}

std::optional<ConfigFile> ConfigStore::read() {
  QFile file(m_path);
  if (!file.exists()) {
    return ConfigFile();
  }
  if (!file.open(QIODevice::ReadOnly)) {
    m_error = label(QT_TRANSLATE_NOOP("ConfigStore", "Cannot read %1: %2"))
                  .arg(m_path, file.errorString());
    return std::nullopt;
  }
  const QByteArray bytes = file.readAll();
  QStringDecoder decoder(QStringDecoder::Utf8);
  const QString text = decoder(bytes);
  if (file.error() != QFile::NoError || decoder.hasError()) {
    m_error =
        label(QT_TRANSLATE_NOOP("ConfigStore", "%1 is not valid UTF-8 text."))
            .arg(m_path);
    return std::nullopt;
  }
  return ConfigFile(text);
}

bool ConfigStore::load() {
  m_error.clear();
  std::optional<ConfigFile> file = read();
  if (!file) {
    return false;
  }
  m_file = std::move(*file);
  return true;
}

bool ConfigStore::save(const Changes& changes) {
  m_error.clear();
  m_diagnostics.clear();
  // Another program can change the file at any time.
  std::optional<ConfigFile> file = read();
  if (!file) {
    return false;
  }
  for (auto change = changes.cbegin(); change != changes.cend(); ++change) {
    if (file->values(change.key()) != m_file.values(change.key())) {
      m_error = label(QT_TRANSLATE_NOOP(
                          "ConfigStore",
                          "Another program changed %1 in the configuration "
                          "file. Open the settings again to continue."))
                    .arg(change.key());
      return false;
    }
    if (change.value()) {
      file->setValues(change.key(), *change.value());
    } else {
      file->remove(change.key());
    }
  }

  const QString text = file->text();
  if (!QDir().mkpath(QFileInfo(m_path).path()) || !validate(text)) {
    return false;
  }
  const QByteArray bytes = text.toUtf8();
  QSaveFile output(m_path);
  if (!output.open(QIODevice::WriteOnly) ||
      output.write(bytes) != bytes.size() || !output.commit()) {
    m_error = label(QT_TRANSLATE_NOOP("ConfigStore", "Cannot write %1: %2"))
                  .arg(m_path, output.errorString());
    return false;
  }
  m_file = std::move(*file);
  return true;
}

// Loads the text with libghostty. The temporary file goes next to the real
// one, so relative includes resolve the same way.
bool ConfigStore::validate(const QString& text) {
  const QByteArray bytes = text.toUtf8();
  QTemporaryFile file(QFileInfo(m_path).dir().filePath(
      QStringLiteral(".qhostty-check-XXXXXX")));
  if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) {
    m_error =
        label(QT_TRANSLATE_NOOP("ConfigStore", "Cannot check the settings: %1"))
            .arg(file.errorString());
    return false;
  }
  const QString prefix = file.fileName() + u':';
  const QStringList messages =
      GhosttyConfig::loadFile(file.fileName()).diagnostics();
  for (const QString& message : messages) {
    // The errors of included files were there before.
    if (message.startsWith(prefix)) {
      m_diagnostics.append(parseDiagnostic(message.mid(prefix.size())));
    }
  }
  if (!m_diagnostics.isEmpty()) {
    m_error = label(QT_TRANSLATE_NOOP(
        "ConfigStore", "Not saved: some settings are not valid."));
  }
  return m_diagnostics.isEmpty();
}

}  // namespace qhostty
