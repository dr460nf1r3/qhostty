#include "CloseQuestion.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QMessageBox>
#include <QPointer>

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("CloseQuestion", text);
}

struct Texts {
  QString title;
  // If the programs are not known.
  QString text;
};

Texts scopeTexts(CloseScope scope) {
  // The contexts are those of the translation files.
  switch (scope) {
    case CloseScope::Terminal:
      return {QCoreApplication::translate("TerminalWidget", "Close terminal?"),
              QCoreApplication::translate(
                  "TerminalWidget",
                  "A process is still running in this terminal.")};
    case CloseScope::Tab:
      return {QCoreApplication::translate("TerminalTab", "Close tab?"),
              QCoreApplication::translate(
                  "TerminalTab",
                  "One or more processes are still running in this tab.")};
    case CloseScope::Tabs:
      return {QCoreApplication::translate("MainWindow", "Close tabs?"),
              QCoreApplication::translate(
                  "MainWindow",
                  "One or more processes are still running in these tabs.")};
    case CloseScope::Window:
      return {QCoreApplication::translate("MainWindow", "Close window?"),
              QCoreApplication::translate(
                  "MainWindow",
                  "One or more processes are still running in this window.")};
    case CloseScope::AllWindows:
      return {QCoreApplication::translate("GhosttyApp", "Close all windows?"),
              QCoreApplication::translate(
                  "GhosttyApp", "One or more processes are still running.")};
  }
  Q_UNREACHABLE_RETURN({});
}

QString programText(QStringList programs) {
  constexpr qsizetype longestList = 5;
  programs.removeDuplicates();
  if (programs.size() == 1) {
    return label(QT_TRANSLATE_NOOP("CloseQuestion", "%1 is still running."))
        .arg(programs.constFirst());
  }
  if (programs.size() > longestList) {
    programs.resize(longestList);
    programs.append(QStringLiteral("…"));
  }
  return label(QT_TRANSLATE_NOOP("CloseQuestion",
                                 "These programs are still running: %1"))
      .arg(programs.join(QStringLiteral(", ")));
}

}  // namespace

CloseAnswer askToClose(QWidget* parent,
                       CloseScope scope,
                       const QStringList& programs) {
  const auto [title, text] = scopeTexts(scope);
  // On the heap, because the parent can delete it.
  const QPointer<QMessageBox> question =
      new QMessageBox(QMessageBox::Question, title,
                      programs.isEmpty() ? text : programText(programs),
                      QMessageBox::Close | QMessageBox::Cancel, parent);
  // A program can choose its name.
  question->setTextFormat(Qt::PlainText);
  question->setDefaultButton(QMessageBox::Cancel);
  auto* stopAsking = new QCheckBox(
      label(QT_TRANSLATE_NOOP("CloseQuestion", "Do not ask again")), question);
  question->setCheckBox(stopAsking);
  const int answer = question->exec();
  if (question == nullptr) {
    return CloseAnswer::Keep;
  }
  const bool stop = stopAsking->isChecked();
  delete question;
  if (answer != QMessageBox::Close) {
    return CloseAnswer::Keep;
  }
  return stop ? CloseAnswer::CloseAndStopAsking : CloseAnswer::Close;
}

}  // namespace qhostty
