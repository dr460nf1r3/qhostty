#pragma once

#include "RowButtons.h"

#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

class QLabel;
class QTableWidget;

namespace qhostty {

// A dialog that edits a list of values, with one table row for each. A
// subclass makes the fields of a row.
class RowsDialog : public QDialog {
  Q_OBJECT

 protected:
  // The names of the table and of the Add button start with the object name.
  RowsDialog(const QString& objectName, QWidget* parent);

  // A subclass calls it first in its constructor. The help is above the table.
  void setTexts(const QString& title,
                const QString& help,
                const QStringList& columns,
                int stretchedColumn);

  // Puts fields for the value in an empty row.
  virtual void fillRow(int row, const QVariant& value) = 0;
  [[nodiscard]] virtual QVariant valueAt(int row) const = 0;
  // For the Add button.
  [[nodiscard]] virtual QVariant newValue() const = 0;

  // A subclass calls it in its constructor.
  void setValues(const QVariantList& values);
  [[nodiscard]] QVariantList values() const;
  // The dialog cannot be accepted while it has an error text.
  void setError(const QString& text);
  [[nodiscard]] QTableWidget* table() const { return m_table; }

 signals:
  void rowsChanged();

 private:
  void insertRow(int row, const QVariant& value);
  void move(int offset);
  void updateButtons();

  QLabel* m_help;
  QTableWidget* m_table;
  RowButtons m_rowButtons;
  QLabel* m_error;
  QPushButton* m_accept;
};

}  // namespace qhostty
