#include "RowButtons.h"

#include <QIcon>
#include <QPushButton>

namespace qhostty {

RowButtons::RowButtons(const QString& removeText,
                       const QString& upText,
                       const QString& downText,
                       QWidget* parent)
    : remove(new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")),
                             removeText,
                             parent)),
      up(new QPushButton(QIcon::fromTheme(QStringLiteral("go-up")),
                         upText,
                         parent)),
      down(new QPushButton(QIcon::fromTheme(QStringLiteral("go-down")),
                           downText,
                           parent)) {}

void RowButtons::update(int currentRow, int rowCount) {
  remove->setEnabled(currentRow >= 0);
  up->setEnabled(currentRow > 0);
  down->setEnabled(currentRow >= 0 && currentRow + 1 < rowCount);
}

}  // namespace qhostty
