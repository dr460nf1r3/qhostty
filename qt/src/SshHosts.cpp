#include "SshHosts.h"

#include "SshLink.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace qhostty {
namespace {

// The same limit as in OpenSSH.
constexpr int maximumDepth = 16;
constexpr qint64 maximumLineLength = 4096;

QStringList includedFiles(const QString& pattern, const QDir& base) {
  const QString path = pattern.startsWith(QStringLiteral("~/"))
                           ? QDir::homePath() + pattern.sliced(1)
                           : base.absoluteFilePath(pattern);
  const QFileInfo info(path);
  QStringList files;
  const QFileInfoList matches = info.dir().entryInfoList(
      {info.fileName()}, QDir::Files | QDir::Hidden, QDir::Name);
  for (const QFileInfo& match : matches) {
    files.append(match.absoluteFilePath());
  }
  return files;
}

void readHosts(const QString& path, const QDir& base, int depth,
               QStringList& hosts) {
  QFile file(path);
  // The user can have no configuration. A pipe would block.
  if (depth > maximumDepth || !QFileInfo(path).isFile() ||
      !file.open(QIODevice::ReadOnly)) {
    return;
  }
  while (!file.atEnd()) {
    const QString line =
        QString::fromUtf8(file.readLine(maximumLineLength)).trimmed();
    if (line.isEmpty() || line.startsWith(u'#')) {
      continue;
    }
    qsizetype end = 0;
    while (end < line.size() && line[end].isLetterOrNumber()) {
      ++end;
    }
    const QString keyword = line.first(end).toLower();
    QString rest = line.sliced(end).trimmed();
    // "Host = name" is also valid.
    if (rest.startsWith(u'=')) {
      rest.remove(0, 1);
    }
    if (keyword == QStringLiteral("include")) {
      for (const QString& pattern : QProcess::splitCommand(rest)) {
        for (const QString& included : includedFiles(pattern, base)) {
          readHosts(included, base, depth + 1, hosts);
        }
      }
    } else if (keyword == QStringLiteral("host")) {
      for (const QString& host : QProcess::splitCommand(rest)) {
        if (SshLink::isValidHost(host) && !hosts.contains(host)) {
          hosts.append(host);
        }
      }
    }
  }
}

}  // namespace

QStringList sshHosts(const QString& configPath) {
  QStringList hosts;
  readHosts(configPath, QFileInfo(configPath).absoluteDir(), 0, hosts);
  return hosts;
}

QStringList sshHosts() {
  return sshHosts(QDir::home().filePath(QStringLiteral(".ssh/config")));
}

}  // namespace qhostty
