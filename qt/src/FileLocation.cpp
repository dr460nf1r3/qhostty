#include "FileLocation.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringView>
#include <QSysInfo>
#include <QUrl>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

#if defined(QHOSTTY_HAS_KIO)
#include <KApplicationTrader>
#include <KIO/CommandLauncherJob>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KService>

#include <QApplication>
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

// The text from each word before the offset to each word after it, longest
// first. File names can have spaces.
QStringList phrasesAt(const QString& line, qsizetype offset) {
  constexpr qsizetype maximumDistance = 8;
  static const QRegularExpression words(QStringLiteral(R"(\S+)"));
  QList<std::pair<qsizetype, qsizetype>> bounds;
  qsizetype current = -1;
  for (auto matches = words.globalMatch(line); matches.hasNext();) {
    const QRegularExpressionMatch match = matches.next();
    if (offset >= match.capturedStart() && offset < match.capturedEnd()) {
      current = bounds.size();
    }
    bounds.emplaceBack(match.capturedStart(), match.capturedEnd());
  }
  if (current < 0) {
    return {};
  }
  const qsizetype first = (std::max)(qsizetype(0), current - maximumDistance);
  const qsizetype last =
      (std::min)(bounds.size() - 1, current + maximumDistance);
  QStringList phrases;
  for (qsizetype start = first; start <= current; ++start) {
    for (qsizetype end = current; end <= last; ++end) {
      if (start < end) {
        const qsizetype from = bounds[start].first;
        phrases += line.sliced(from, bounds[end].second - from);
      }
    }
  }
  std::ranges::stable_sort(phrases, std::ranges::greater{}, &QString::size);
  return phrases;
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

// The texts in brackets around the offset, such as in "Read(file)". The name of
// the file can have brackets too.
QStringList bracketedAt(const QString& line, qsizetype offset) {
  const auto positions = [&line](qsizetype from, qsizetype to, char16_t sign) {
    QList<qsizetype> found;
    for (qsizetype index = from; index < to; ++index) {
      if (line[index] == sign) {
        found += index;
      }
    }
    return found;
  };
  constexpr std::array<std::pair<char16_t, char16_t>, 3> brackets{
      {{u'(', u')'}, {u'[', u']'}, {u'<', u'>'}}};
  QStringList texts;
  for (const auto& [open, close] : brackets) {
    const QList<qsizetype> ends = positions(offset, line.size(), close);
    for (const qsizetype start : positions(0, offset, open)) {
      for (const qsizetype end : ends) {
        texts += line.sliced(start + 1, end - start - 1);
      }
    }
  }
  constexpr qsizetype maximumCount = 16;
  return texts.first((std::min)(texts.size(), maximumCount));
}

QString existingPath(const QString& text, const QString& workingDirectory) {
  QString path = text;
  if (path.startsWith(QStringLiteral("file:"))) {
    // Programs such as ls add the name of the computer.
    QUrl url(path);
    if (url.host() == QStringLiteral("localhost") ||
        url.host().compare(QSysInfo::machineHostName(), Qt::CaseInsensitive) ==
            0) {
      url.setHost(QString());
    }
    path = url.host().isEmpty() ? url.toLocalFile() : QString();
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
  const QString path = match.hasMatch()
                           ? existingPath(match.captured(1), workingDirectory)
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

  for (const char16_t quote : {u'\'', u'"', u'`'}) {
    if (FileLocation location =
            localFile(quotedAt(line, column, quote), workingDirectory);
        !location.path.isEmpty()) {
      return location;
    }
  }
  for (const QString& bracketed : bracketedAt(line, column)) {
    if (FileLocation location = localFile(bracketed, workingDirectory);
        !location.path.isEmpty()) {
      return location;
    }
  }
  static const QRegularExpression around(
      QStringLiteral(R"(^[(\[{<'"`]+|[)\]}>'"`,;:.!?]+$)"));
  for (const QString& phrase : phrasesAt(line, column)) {
    for (const QString& path : {phrase, QString(phrase).remove(around)}) {
      // Not localFile(), as the message after "main.cpp:42:" is not a file.
      if (const QString file = existingPath(path, workingDirectory);
          !file.isEmpty()) {
        return {file};
      }
    }
  }

  const QString word = wordAt(line, column);
  QStringList candidates = {word};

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

FileLocation linkedFile(const QString& link,
                        const QString& text,
                        qsizetype offset,
                        const QString& workingDirectory) {
  const FileLocation linked = localFile(link, workingDirectory);
  if (!linked.path.isEmpty() && link.startsWith(QStringLiteral("file:"))) {
    return linked;
  }
  const FileLocation shown = localFileAt(text, offset, workingDirectory);
  return shown.path.size() > linked.path.size() ? shown : linked;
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
  // The job deletes itself. It does not run programs.
  auto* job = new KIO::OpenUrlJob(QUrl::fromLocalFile(location.path));
  job->setUiDelegate(KIO::createDefaultJobUiDelegate(
      KJobUiDelegate::AutoHandlingEnabled, QApplication::activeWindow()));
  job->start();
  return true;
#else
  return QDesktopServices::openUrl(QUrl::fromLocalFile(location.path));
#endif
}

}  // namespace qhostty
