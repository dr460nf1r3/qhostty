#include "RowsDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace qhostty {

RowsDialog::RowsDialog(const QString& objectName, QWidget* parent)
    : QDialog(parent),
      m_help(new QLabel(this)),
      m_table(new QTableWidget(this)),
      m_rowButtons(tr("Remove"), tr("Up"), tr("Down"), this),
      m_error(new QLabel(this)) {
  resize(620, 360);
  m_table->setObjectName(objectName);
  m_table->verticalHeader()->hide();
  m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
  m_table->setSelectionMode(QAbstractItemView::SingleSelection);

  m_help->setWordWrap(true);
  m_error->setWordWrap(true);
  m_error->hide();
  auto* add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")),
                              tr("Add"), this);
  add->setObjectName(objectName + QStringLiteral("-add"));
  auto* row = new QHBoxLayout();
  for (QPushButton* button :
       {add, m_rowButtons.remove, m_rowButtons.up, m_rowButtons.down}) {
    button->setAutoDefault(false);
    row->addWidget(button);
  }
  row->addStretch(1);
  auto* buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  m_accept = buttons->button(QDialogButtonBox::Ok);
  auto* layout = new QVBoxLayout(this);
  layout->addWidget(m_help);
  layout->addWidget(m_table, 1);
  layout->addWidget(m_error);
  layout->addLayout(row);
  layout->addWidget(buttons);

  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(add, &QPushButton::clicked, this, [this] {
    insertRow(m_table->rowCount(), newValue());
    m_table->selectRow(m_table->rowCount() - 1);
    emit rowsChanged();
  });
  connect(m_rowButtons.remove, &QPushButton::clicked, this, [this] {
    m_table->removeRow(m_table->currentRow());
    updateButtons();
    emit rowsChanged();
  });
  connect(m_rowButtons.up, &QPushButton::clicked, this, [this] { move(-1); });
  connect(m_rowButtons.down, &QPushButton::clicked, this, [this] { move(1); });
  // A click on a field in a row does not select the row.
  connect(
      qApp, &QApplication::focusChanged, m_table,
      [this](const QWidget*, const QWidget* now) {
        for (int index = 0; index < m_table->rowCount(); ++index) {
          for (int column = 0; column < m_table->columnCount(); ++column) {
            if (now != nullptr && m_table->cellWidget(index, column) == now) {
              // In another column, the table takes the focus.
              m_table->setCurrentCell(index, column);
            }
          }
        }
      });
  connect(m_table, &QTableWidget::currentCellChanged, this,
          &RowsDialog::updateButtons);
  updateButtons();
}

void RowsDialog::setTexts(const QString& title,
                          const QString& help,
                          const QStringList& columns,
                          int stretchedColumn) {
  setWindowTitle(title);
  m_help->setText(help);
  m_table->setColumnCount(static_cast<int>(columns.size()));
  m_table->setHorizontalHeaderLabels(columns);
  m_table->horizontalHeader()->setSectionResizeMode(stretchedColumn,
                                                    QHeaderView::Stretch);
}

void RowsDialog::setValues(const QVariantList& values) {
  for (const QVariant& value : values) {
    insertRow(m_table->rowCount(), value);
  }
}

QVariantList RowsDialog::values() const {
  QVariantList result;
  for (int row = 0; row < m_table->rowCount(); ++row) {
    result.append(valueAt(row));
  }
  return result;
}

void RowsDialog::setError(const QString& text) {
  m_error->setText(text);
  m_error->setVisible(!text.isEmpty());
  m_accept->setEnabled(text.isEmpty());
}

void RowsDialog::insertRow(int row, const QVariant& value) {
  m_table->insertRow(row);
  fillRow(row, value);
}

void RowsDialog::move(int offset) {
  const int from = m_table->currentRow();
  const int to = from + offset;
  if (from < 0 || to < 0 || to >= m_table->rowCount()) {
    return;
  }
  const QVariant value = valueAt(from);
  m_table->removeRow(from);
  insertRow(to, value);
  m_table->selectRow(to);
}

void RowsDialog::updateButtons() {
  m_rowButtons.update(m_table->currentRow(), m_table->rowCount());
}

}  // namespace qhostty
