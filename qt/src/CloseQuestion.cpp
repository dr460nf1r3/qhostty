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

CloseAnswer confirmClose(QWidget* parent,
                         const QString& title,
                         const QString& text,
                         const QStringList& programs) {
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
