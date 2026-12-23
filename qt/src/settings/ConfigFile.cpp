#include "settings/ConfigFile.h"

#include <algorithm>

namespace qhostty {

namespace {

// Empty for comments and empty lines.
QString keyOf(const QString& line) {
  const QString trimmed = line.trimmed();
  if (trimmed.isEmpty() || trimmed.startsWith(u'#')) {
    return {};
  }
  const qsizetype separator = trimmed.indexOf(u'=');
  return separator < 0 ? trimmed : trimmed.left(separator).trimmed();
}

QString valueOf(const QString& line) {
  const qsizetype separator = line.indexOf(u'=');
  return separator < 0 ? QString() : line.mid(separator + 1).trimmed();
}

}  // namespace

ConfigFile::ConfigFile(QString text) {
  m_finalNewline = text.isEmpty() || text.endsWith(u'\n');
  if (text.endsWith(u'\n')) {
    text.chop(1);
  }
  if (!text.isEmpty()) {
    m_lines = text.split(u'\n');
  }
}

QString ConfigFile::text() const {
  QString result = m_lines.join(u'\n');
  if (m_finalNewline && !m_lines.isEmpty()) {
    result.append(u'\n');
  }
  return result;
}

QStringList ConfigFile::values(const QString& key) const {
  QStringList result;
  for (const QString& line : m_lines) {
    if (keyOf(line) == key) {
      result.append(valueOf(line));
    }
  }
  return result;
}

void ConfigFile::setValues(const QString& key, const QStringList& values) {
  // An empty value sets the key to its empty state, for example no font.
  const QStringList wanted = values.isEmpty() ? QStringList{{}} : values;
  QList<qsizetype> lines;
  for (qsizetype index = 0; index < m_lines.size(); ++index) {
    if (keyOf(m_lines.at(index)) == key) {
      lines.append(index);
    }
  }

  // Keep the equal lines at the start and at the end.
  const qsizetype common = (std::min)(lines.size(), wanted.size());
  qsizetype first = 0;
  while (first < common &&
         valueOf(m_lines.at(lines.at(first))) == wanted.at(first)) {
    ++first;
  }
  qsizetype last = 0;
  while (last < common - first &&
         valueOf(m_lines.at(lines.at(lines.size() - 1 - last))) ==
             wanted.at(wanted.size() - 1 - last)) {
    ++last;
  }

  qsizetype position = m_lines.size();
  if (first < lines.size()) {
    position = lines.at(first);
  } else if (!lines.isEmpty()) {
    position = lines.constLast() + 1;
  }
  for (qsizetype index = lines.size() - last - 1; index >= first; --index) {
    m_lines.removeAt(lines.at(index));
  }
  for (qsizetype index = first; index < wanted.size() - last; ++index) {
    m_lines.insert(position++, key + QStringLiteral(" = ") + wanted.at(index));
  }
}

void ConfigFile::remove(const QString& key) {
  m_lines.removeIf([&key](const QString& line) { return keyOf(line) == key; });
}

}  // namespace qhostty
