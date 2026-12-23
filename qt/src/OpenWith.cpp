#include "OpenWith.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <utility>

#if defined(QHOSTTY_HAS_KIO)
#include <KFileItem>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KIO/OpenFileManagerWindowJob>

#include <QAction>
#include <QMenu>
#include <QPointer>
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

}  // namespace

QString localPath(const QString& text, const QString& workingDirectory) {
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

QString localPathAt(const QString& text,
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
  static const QRegularExpression lineNumber(QStringLiteral(R"(:\d+(:\d+)?$)"));
  static const QRegularExpression escape(QStringLiteral(R"(\\(.))"));
  QString trimmed = word;
  trimmed.remove(around);
  candidates += trimmed;
  candidates += QString(trimmed).remove(lineNumber);
  candidates += QString(trimmed).replace(escape, QStringLiteral("\\1"));
  // An option such as --file=path.
  if (const qsizetype equals = trimmed.indexOf(u'='); equals >= 0) {
    candidates += trimmed.sliced(equals + 1);
  }

  for (const QString& candidate : std::as_const(candidates)) {
    if (const QString path = localPath(candidate, workingDirectory);
        !path.isEmpty()) {
      return path;
    }
  }
  return {};
}

#if defined(QHOSTTY_HAS_KIO)
QObject* addOpenWith(QMenu* menu, const QString& path) {
  if (path.isEmpty()) {
    return nullptr;
  }
  const QList<QAction*> before = menu->actions();
  auto* actions = new KFileItemActions(menu);
  actions->setParentWidget(menu->parentWidget());
  actions->setItemListProperties(KFileItemListProperties(
      KFileItemList{KFileItem(QUrl::fromLocalFile(path))}));
  QAction* separator = menu->addSeparator();
  actions->insertOpenWithActionsTo(nullptr, menu, {});

  // KIO makes the menu the parent of the actions.
  for (QAction* action : menu->actions()) {
    if (before.contains(action)) {
      continue;
    }
    if (action != separator) {
      action->setToolTip(path);
    }
    QObject* owner = action;
    if (action->menu() != nullptr) {
      owner = action->menu();
    }
    QObject::connect(actions, &QObject::destroyed, owner,
                     &QObject::deleteLater);
    QObject::connect(actions, &QObject::destroyed, menu,
                     [menu, action = QPointer<QAction>(action)]() {
                       if (action != nullptr) {
                         menu->removeAction(action);
                       }
                     });
  }
  return actions;
}
#else
QObject* addOpenWith(QMenu*, const QString&) {
  return nullptr;
}
#endif

void showInFileManager(const QString& path) {
  const QFileInfo info(path);
  if (!info.exists()) {
    return;
  }
#if defined(QHOSTTY_HAS_KIO)
  if (!info.isDir()) {
    KIO::highlightInFileManager({QUrl::fromLocalFile(path)});
    return;
  }
#endif
  QDesktopServices::openUrl(QUrl::fromLocalFile(
      info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
}

}  // namespace qhostty
