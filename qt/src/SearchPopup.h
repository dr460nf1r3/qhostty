#pragma once

#include <QFrame>
#include <QPointer>
#include <QString>

class QIcon;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class TerminalWidget;

// A list with a search field for a terminal. It is at the top of its parent,
// and closes when it loses the focus.
class SearchPopup : public QFrame {
  Q_OBJECT

 public:
  SearchPopup(TerminalWidget* source, QWidget* parent);

 protected:
  struct Row {
    // Identifies the row.
    qsizetype index;
    QString text;
    // On the right side.
    QString detail;
    QString toolTip;
  };

  // Adds the rows for the text in the search field.
  virtual void addRows(const QString& text) = 0;
  // The text below the list for the current row.
  [[nodiscard]] virtual QString description(qsizetype index) const = 0;
  virtual void execute(qsizetype index) = 0;

  // Fills the list. A subclass calls it in its constructor.
  void refresh();
  void addRow(const Row& row, const QIcon& icon);
  // -1 if the list is empty.
  [[nodiscard]] qsizetype currentIndex() const;
  [[nodiscard]] QLineEdit* searchField() const { return m_search; }
  [[nodiscard]] TerminalWidget* source() const { return m_source; }

  bool eventFilter(QObject* watched, QEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  void updatePosition();
  void executeItem(const QTreeWidgetItem* item);

  QPointer<TerminalWidget> m_source;
  QLineEdit* m_search;
  QTreeWidget* m_list;
  QLabel* m_description;
};
