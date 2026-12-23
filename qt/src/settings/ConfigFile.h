#pragma once

#include <QString>
#include <QStringList>

namespace qhostty {

// Edits the text of a Ghostty config file. Only the lines of the changed
// keys change; comments, empty lines and the order of the other lines stay.
class ConfigFile final {
 public:
  explicit ConfigFile(QString text = {});

  [[nodiscard]] QString text() const;
  // The values of the key in this file, in order.
  [[nodiscard]] QStringList values(const QString& key) const;
  // Changes only the lines whose value differs. New lines go where the first
  // changed line was, or to the end of the file.
  void setValues(const QString& key, const QStringList& values);
  // Removes all lines of the key, so the default applies.
  void remove(const QString& key);

 private:
  QStringList m_lines;
  bool m_finalNewline = true;
};

}  // namespace qhostty
