#include "FileLocation.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringView>
#include <QUrl>

#include <utility>

#if defined(QHOSTTY_HAS_KIO)
#include <KApplicationTrader>
#include <KIO/CommandLauncherJob>
#include <KService>

#include <QMimeDatabase>
#include <QProcess>
#endif

namespace qhostty {
namespace {

// The word around the offset. A backslash keeps the next space in the word.
QString wordAt(const QString& line, qsizetype offset) {
  const auto separates = [&line](qsizetype index) {
    return line[index].isSpace() && (index == 0 || line[index - 1] != u'\\');
  };
  if (separates(offset)) {
    return {};
  }
  qsizetype start = offset;
  while (start > 0 && !separates(start - 1)) {
    --start;
  }
  qsizetype end = offset + 1;
  while (end < line.size() && !separates(end)) {
    ++end;
  }
  return line.sliced(start, end - start);
}

// The text in quotes around the offset.
QString quotedAt(const QString& line, qsizetype offset, char16_t quote) {
  if (QStringView(line).first(offset).count(quote) % 2 == 0) {
    return {};
  }
  const qsizetype start = line.lastIndexOf(quote, offset - 1) + 1;
  const qsizetype end = line.indexOf(quote, offset);
  return end < 0 ? QString() : line.sliced(start, end - start);
}

QString existingPath(const QString& text, const QString& workingDirectory) {
  QString path = text;
  if (path.startsWith(QStringLiteral("file:"))) {
    path = QUrl(path).toLocalFile();
  } else if (path == QStringLiteral("~") ||
             path.startsWith(QStringLiteral("~/"))) {
    path.replace(0, 1, QDir::homePath());
  }
  if (path.isEmpty()) {
    return {};
  }
  if (QDir::isRelativePath(path)) {
    if (workingDirectory.isEmpty()) {
      return {};
    }
    path = QDir(workingDirectory).filePath(path);
  }
  return QFileInfo::exists(path) ? QDir::cleanPath(path) : QString();
}

#if defined(QHOSTTY_HAS_KIO)
bool openInEditor(const FileLocation& location) {
  const KService::Ptr service = KApplicationTrader::preferredService(
      QMimeDatabase().mimeTypeForFile(location.path).name());
  if (!service) {
    return false;
  }
  const std::optional<QStringList> arguments =
      editorArguments(service->desktopEntryName(), location);
  QStringList command = QProcess::splitCommand(service->exec());
  // The fields for the files, such as "%U". Flatpak puts them in "@@".
  command.removeIf([](const QString& word) {
    return word.startsWith(u'%') || word.startsWith(QStringLiteral("@@"));
  });
  if (!arguments || command.isEmpty()) {
    return false;
  }
  const QString program = command.takeFirst();
  // The job deletes itself.
  auto* job = new KIO::CommandLauncherJob(program, command + *arguments);
  job->setDesktopName(service->desktopEntryName());
  job->start();
  return true;
}
#endif

}  // namespace

FileLocation localFile(const QString& text, const QString& workingDirectory) {
  if (const QString path = existingPath(text, workingDirectory);
      !path.isEmpty()) {
    return {path};
  }
  // Compilers write "file:line:column", and grep "file:line:text".
  static const QRegularExpression suffix(
      QStringLiteral(R"(\A(.+?):(\d+)(?::(\d+))?(?::.*)?\z)"));
  const QRegularExpressionMatch match = suffix.match(text);
  const QString path =
      match.hasMatch() ? existingPath(match.captured(1), workingDirectory)
                       : QString();
  if (path.isEmpty()) {
    return {};
  }
  return {path, match.captured(2).toInt(), match.captured(3).toInt()};
}

FileLocation localFileAt(const QString& text,
                         qsizetype offset,
                         const QString& workingDirectory) {
  if (offset < 0 || offset >= text.size() || text[offset] == u'\n') {
    return {};
  }
  const qsizetype start =
      offset == 0 ? 0 : text.lastIndexOf(u'\n', offset - 1) + 1;
  const qsizetype end = text.indexOf(u'\n', offset);
  const QString line =
      text.sliced(start, (end < 0 ? text.size() : end) - start);
  const qsizetype column = offset - start;

  QStringList candidates;
  for (const char16_t quote : {u'\'', u'"', u'`'}) {
    candidates += quotedAt(line, column, quote);
  }
  const QString word = wordAt(line, column);
  candidates += word;

  static const QRegularExpression around(
      QStringLiteral(R"(^[(\[{<'"`]+|[)\]}>'"`,;:.!?]+$)"));
  static const QRegularExpression escape(QStringLiteral(R"(\\(.))"));
  QString trimmed = word;
  trimmed.remove(around);
  candidates += trimmed;
  candidates += QString(trimmed).replace(escape, QStringLiteral("\\1"));
  // An option such as --file=path.
  if (const qsizetype equals = trimmed.indexOf(u'='); equals >= 0) {
    candidates += trimmed.sliced(equals + 1);
  }

  for (const QString& candidate : std::as_const(candidates)) {
    if (FileLocation location = localFile(candidate, workingDirectory);
        !location.path.isEmpty()) {
      return location;
    }
  }
  return {};
}

std::optional<QStringList> editorArguments(const QString& desktopId,
                                           const FileLocation& location) {
  static const QSet<QString> kateStyle{
      QStringLiteral("org.kde.kate"),
      QStringLiteral("org.kde.kwrite"),
  };
  static const QSet<QString> gotoStyle{
      QStringLiteral("code"),
      QStringLiteral("code-oss"),
      QStringLiteral("codium"),
      QStringLiteral("com.visualstudio.code"),
      QStringLiteral("com.vscodium.codium"),
  };
  static const QSet<QString> suffixStyle{
      QStringLiteral("dev.zed.Zed"),
      QStringLiteral("org.kde.kdevelop"),
      QStringLiteral("sublime_text"),
  };
  if (location.line <= 0) {
    return std::nullopt;
  }
  const QString line = QString::number(location.line);
  const QString column = QString::number((std::max)(1, location.column));
  const QString withSuffix = location.path + u':' + line + u':' + column;
  if (kateStyle.contains(desktopId)) {
    return QStringList{QStringLiteral("--line"), line,
                       QStringLiteral("--column"), column, location.path};
  }
  if (gotoStyle.contains(desktopId)) {
    return QStringList{QStringLiteral("--goto"), withSuffix};
  }
  if (suffixStyle.contains(desktopId)) {
    return QStringList{withSuffix};
  }
  return std::nullopt;
}

bool openFile(const FileLocation& location) {
#if defined(QHOSTTY_HAS_KIO)
  if (location.line > 0 && openInEditor(location)) {
    return true;
  }
#endif
  return QDesktopServices::openUrl(QUrl::fromLocalFile(location.path));
}

}  // namespace qhostty
