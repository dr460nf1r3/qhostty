#include "FileDrop.h"

#include "DropText.h"
#include "SshLink.h"
#include "TerminalProcess.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QAction>
#include <QCoreApplication>
#include <QDropEvent>
#include <QFileInfo>
#include <QIcon>
#include <QInputDialog>
#include <QList>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <optional>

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

// Shells and tmux put "user@host: folder" in the title.
QString directoryInTitle(const QString& title) {
  static const QRegularExpression pattern(
      QStringLiteral(R"(\A[^\s@:]+@[^\s:]+:\s*([~/].*)\z)"));
  return pattern.match(title).captured(1);
}

QStringList localPaths(const QMimeData& mime) {
  QStringList paths;
  for (const QUrl& url : mime.urls()) {
    paths.append(url.toLocalFile());
  }
  return paths;
}

void askAndSend(TerminalWidget* terminal,
                const SshLink& link,
                const QStringList& files) {
  auto* dialog = new QInputDialog(terminal);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setObjectName(QStringLiteral("qhostty-send-files"));
  dialog->setWindowTitle(
      label(QT_TRANSLATE_NOOP("FileDrop", "Send to %1")).arg(link.host));
  dialog->setLabelText(
      label(QT_TRANSLATE_NOOP("FileDrop",
                              "Folder on %1 (empty for the home folder):"))
          .arg(link.displayName()));
  dialog->setTextValue(directoryInTitle(terminal->title()));
  // In a split, so that scp can ask for a password and show its progress.
  QObject::connect(
      dialog, &QInputDialog::textValueSelected, terminal,
      [terminal, link, files](const QString& directory) {
        if (TerminalTab* tab = TerminalTab::tabOf(terminal)) {
          tab->newSplit(
              terminal, GHOSTTY_SPLIT_DIRECTION_DOWN,
              {.command = link.copyCommand(files, directory.trimmed()),
               .successText = label(QT_TRANSLATE_NOOP("FileDrop", "Sent to %1"))
                                  .arg(link.displayName())});
        }
      });
  dialog->open();
}

QAction* sendAction(TerminalWidget* terminal,
                    const SshLink& link,
                    const QMimeData& mime,
                    QObject* parent) {
  auto* send = new QAction(
      QIcon::fromTheme(QStringLiteral("document-send")),
      label(QT_TRANSLATE_NOOP("FileDrop", "Send to %1…")).arg(link.host),
      parent);
  QObject::connect(send, &QAction::triggered, terminal,
                   [terminal, link, files = localPaths(mime)] {
                     askAndSend(terminal, link, files);
                   });
  return send;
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
  const std::optional<SshLink> link = foregroundSsh(terminal->surface());
#if defined(QHOSTTY_HAS_KIO)
  // The folder that the user sees over SSH is not on this computer.
  if (const QString directory = terminal->currentDirectory();
      !link && !directory.isEmpty()) {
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
  if (link) {
    menu->addAction(sendAction(terminal, *link, *event.mimeData(), menu));
  }
  menu->popup(terminal->mapToGlobal(event.position().toPoint()));
}

}  // namespace qhostty
