#include "FileDrop.h"

#include "DropText.h"
#include "TerminalProcess.h"
#include "TerminalWidget.h"

#include <QAction>
#include <QCoreApplication>
#include <QDropEvent>
#include <QFileInfo>
#include <QIcon>
#include <QList>
#include <QMenu>
#include <QMimeData>
#include <QUrl>

#include <algorithm>

#if defined(QHOSTTY_HAS_KIO)
#include <KIO/DropJob>
#include <KJobUiDelegate>
#include <KJobWidgets>
#endif

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("FileDrop", text);
}

// The actions of Qhostty. KIO adds its own.
QList<QAction*> terminalActions(TerminalWidget* terminal,
                                const QMimeData& mime,
                                QObject* parent) {
  const QList<QUrl> urls = mime.urls();
  auto* paste = new QAction(
      QIcon::fromTheme(QStringLiteral("edit-paste")),
      urls.size() == 1 ? label(QT_TRANSLATE_NOOP("FileDrop", "Paste Path"))
                       : label(QT_TRANSLATE_NOOP("FileDrop", "Paste Paths")),
      parent);
  QObject::connect(
      paste, &QAction::triggered, terminal,
      [terminal, text = ghosttyDropText(mime)] { terminal->pasteText(text); });
  QList<QAction*> actions{paste};

  const QString path = urls.first().toLocalFile();
  const QString input = changeDirectoryInput(path);
  // A running program would get the command as its input.
  if (urls.size() == 1 && QFileInfo(path).isDir() && !input.isEmpty() &&
      isShellIdle(terminal->surface())) {
    auto* change = new QAction(
        QIcon::fromTheme(QStringLiteral("folder-open")),
        label(QT_TRANSLATE_NOOP("FileDrop", "Change to This Folder")), parent);
    QObject::connect(change, &QAction::triggered, terminal, [terminal, input] {
      // A program can start while the menu is open.
      if (isShellIdle(terminal->surface())) {
        terminal->writeInput(input);
      }
    });
    actions.append(change);
  }
  return actions;
}

}  // namespace

QString changeDirectoryInput(const QString& path) {
  const bool hasControl =
      std::any_of(path.cbegin(), path.cend(), [](QChar character) {
        return character.category() == QChar::Other_Control;
      });
  if (path.isEmpty() || hasControl) {
    return {};
  }
  // Ctrl+E and Ctrl+U remove a command that is not finished.
  return QStringLiteral(
             "\x05\x15"
             " cd ") +
         ghosttyShellQuote(path) + u'\r';
}

bool hasOnlyLocalFiles(const QMimeData& mime) {
  const QList<QUrl> urls = mime.urls();
  return !urls.isEmpty() &&
         std::all_of(urls.cbegin(), urls.cend(),
                     [](const QUrl& url) { return url.isLocalFile(); });
}

void showFileDropMenu(TerminalWidget* terminal, const QDropEvent& event) {
#if defined(QHOSTTY_HAS_KIO)
  if (const QString directory = terminal->currentDirectory();
      !directory.isEmpty()) {
    KIO::DropJob* job = KIO::drop(&event, QUrl::fromLocalFile(directory));
    KJobWidgets::setWindow(job, terminal);
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    job->setApplicationActions(
        terminalActions(terminal, *event.mimeData(), job));
    return;
  }
#endif
  auto* menu = new QMenu(terminal);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->addActions(terminalActions(terminal, *event.mimeData(), menu));
  menu->popup(terminal->mapToGlobal(event.position().toPoint()));
}

}  // namespace qhostty
