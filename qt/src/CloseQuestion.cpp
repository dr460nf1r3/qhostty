#include "CloseQuestion.h"

#include <QMessageBox>
#include <QPointer>

namespace qhostty {

bool confirmClose(QWidget* parent, const QString& title, const QString& text) {
  // On the heap, because the parent can delete it.
  const QPointer<QMessageBox> question = new QMessageBox(
      QMessageBox::Question, title, text,
      QMessageBox::Close | QMessageBox::Cancel, parent);
  question->setDefaultButton(QMessageBox::Cancel);
  const int answer = question->exec();
  if (question == nullptr) {
    return false;
  }
  delete question;
  return answer == QMessageBox::Close;
}

}  // namespace qhostty
