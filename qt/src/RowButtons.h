#pragma once

class QPushButton;
class QString;
class QWidget;

namespace qhostty {

// The buttons that remove and move the current row of a list. The dialogs
// translate the texts.
struct RowButtons {
  RowButtons(const QString& removeText,
             const QString& upText,
             const QString& downText,
             QWidget* parent);

  void update(int currentRow, int rowCount);

  QPushButton* remove;
  QPushButton* up;
  QPushButton* down;
};

}  // namespace qhostty
