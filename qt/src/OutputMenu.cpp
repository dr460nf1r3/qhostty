#include "OutputMenu.h"

#include "MainWindow.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TerminalWidget.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QMenu>
#include <QPrintDialog>
#include <QPrinter>
#include <QSaveFile>
#include <QTextDocument>

#include <functional>

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("OutputMenu", text);
}

TerminalWidget* terminalOf(QWidget* owner) {
  if (auto* terminal = qobject_cast<TerminalWidget*>(owner)) {
    return terminal;
  }
  const auto* window = qobject_cast<MainWindow*>(owner);
  const TerminalTab* tab = window != nullptr ? window->currentTab() : nullptr;
  return tab != nullptr ? tab->activeTerminal() : nullptr;
}

void report(const QWidget* source, const QString& message) {
  if (auto* window = qobject_cast<MainWindow*>(source->window())) {
    window->showToast(message);
  }
}

void saveOutput(TerminalWidget* terminal) {
  const QString text = label(QT_TRANSLATE_NOOP("OutputMenu", "Text (*.txt)"));
  const QString html = label(QT_TRANSLATE_NOOP("OutputMenu", "HTML (*.html)"));
  auto* dialog = new QFileDialog(
      terminal->window(), label(QT_TRANSLATE_NOOP("OutputMenu", "Save Output")),
      terminal->currentDirectory());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  dialog->setNameFilters({text, html});
  dialog->setDefaultSuffix(QStringLiteral("txt"));
  QObject::connect(dialog, &QFileDialog::filterSelected, dialog,
                   [dialog, html](const QString& filter) {
                     dialog->setDefaultSuffix(filter == html
                                                  ? QStringLiteral("html")
                                                  : QStringLiteral("txt"));
                   });
  QObject::connect(
      dialog, &QFileDialog::fileSelected, terminal,
      [terminal](const QString& path) {
        const bool isHtml =
            path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive);
        QByteArray content =
            exportText(terminal->surface(), GHOSTTY_EXPORT_SCREEN,
                       isHtml ? GHOSTTY_EXPORT_HTML : GHOSTTY_EXPORT_PLAIN);
        if (content.isEmpty()) {
          report(terminal, label(QT_TRANSLATE_NOOP("OutputMenu",
                                                   "Cannot save the output")));
          return;
        }
        if (isHtml) {
          content.prepend("<!DOCTYPE html>\n<meta charset=\"utf-8\">\n");
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) ||
            file.write(content) != content.size() || !file.commit()) {
          report(terminal, label(QT_TRANSLATE_NOOP("OutputMenu",
                                                   "Cannot save the output")));
        }
      });
  dialog->open();
}

void printOutput(TerminalWidget* terminal) {
  auto* dialog = new QPrintDialog(terminal->window());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  const bool hasSelection = ghostty_surface_has_selection(terminal->surface());
  dialog->setOption(QAbstractPrintDialog::PrintSelection, hasSelection);
  if (hasSelection) {
    dialog->setPrintRange(QAbstractPrintDialog::Selection);
  }
  QObject::connect(
      dialog, qOverload<QPrinter*>(&QPrintDialog::accepted), terminal,
      [terminal](QPrinter* printer) {
        const bool selection = printer->printRange() == QPrinter::Selection;
        // Without colors, because those are for the terminal background.
        QTextDocument document(QString::fromUtf8(exportText(
            terminal->surface(),
            selection ? GHOSTTY_EXPORT_SELECTION : GHOSTTY_EXPORT_SCREEN,
            GHOSTTY_EXPORT_PLAIN)));
        document.setDefaultFont(
            QFontDatabase::systemFont(QFontDatabase::FixedFont));
        document.print(printer);
      });
  dialog->open();
}

void copyLastOutput(TerminalWidget* terminal) {
  const QByteArray output = exportText(
      terminal->surface(), GHOSTTY_EXPORT_LAST_OUTPUT, GHOSTTY_EXPORT_PLAIN);
  if (output.isEmpty()) {
    report(terminal, label(QT_TRANSLATE_NOOP(
                         "OutputMenu", "The last command has no output")));
    return;
  }
  QGuiApplication::clipboard()->setText(QString::fromUtf8(output));
}

}  // namespace

void addOutputMenu(QMenu* menu, QWidget* owner) {
  QMenu* output =
      menu->addMenu(label(QT_TRANSLATE_NOOP("OutputMenu", "Output")));
  output->setIcon(QIcon::fromTheme(QStringLiteral("text-x-generic")));
  output->setObjectName(QStringLiteral("qhostty-output-menu"));
  const auto add = [output, owner](
                       const QString& icon, const char* text,
                       const std::function<void(TerminalWidget*)>& run) {
    QObject::connect(
        output->addAction(QIcon::fromTheme(icon), label(text)),
        &QAction::triggered, owner, [owner, run] {
          TerminalWidget* terminal = terminalOf(owner);
          if (terminal != nullptr && terminal->surface() != nullptr) {
            run(terminal);
          }
        });
  };
  const auto runAction = [](const char* action) {
    return [action](TerminalWidget* terminal) {
      terminal->runBindingAction(QString::fromLatin1(action));
    };
  };
  add(QStringLiteral("go-up"),
      QT_TRANSLATE_NOOP("OutputMenu", "Previous Command"),
      runAction("jump_to_prompt:-1"));
  add(QStringLiteral("go-down"),
      QT_TRANSLATE_NOOP("OutputMenu", "Next Command"),
      runAction("jump_to_prompt:1"));
  add(QStringLiteral("edit-copy"),
      QT_TRANSLATE_NOOP("OutputMenu", "Copy Output of Last Command"),
      copyLastOutput);
  output->addSeparator();
  add(QStringLiteral("document-save-as"),
      QT_TRANSLATE_NOOP("OutputMenu", "Save Output…"), saveOutput);
  add(QStringLiteral("document-print"),
      QT_TRANSLATE_NOOP("OutputMenu", "Print…"), printOutput);
}

}  // namespace qhostty
