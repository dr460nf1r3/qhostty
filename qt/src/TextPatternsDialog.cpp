#include "TextPatternsDialog.h"

#include <QFontDatabase>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTableWidget>

namespace qhostty {
namespace {

enum Column {
  NameColumn,
  PatternColumn,
};

constexpr int nameWidth = 160;

}  // namespace

TextPatternsDialog::TextPatternsDialog(const QList<TextPattern>& patterns,
                                       QWidget* parent)
    : RowsDialog(QStringLiteral("qhostty-text-patterns"), parent) {
  setTexts(tr("Text Patterns"),
           tr("Pick Link or Text also lists the texts that match these "
              "regular expressions. With a group in parentheses, only "
              "the text of the first group is used."),
           {tr("Name"), tr("Regular Expression")}, PatternColumn);
  table()->setColumnWidth(NameColumn, nameWidth);
  connect(this, &RowsDialog::rowsChanged, this, &TextPatternsDialog::validate);
  QVariantList values;
  for (const TextPattern& pattern : patterns) {
    values.append(QVariant::fromValue(pattern));
  }
  setValues(values);
  validate();
}

QList<TextPattern> TextPatternsDialog::patterns() const {
  QList<TextPattern> result;
  for (const QVariant& value : values()) {
    if (const auto pattern = value.value<TextPattern>();
        !pattern.pattern.isEmpty()) {
      result.append(pattern);
    }
  }
  return result;
}

void TextPatternsDialog::fillRow(int row, const QVariant& value) {
  const auto [name, pattern] = value.value<TextPattern>();
  auto* nameField = new QLineEdit(name, table());
  nameField->setPlaceholderText(tr("Ticket"));
  auto* patternField = new QLineEdit(pattern, table());
  patternField->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  patternField->setPlaceholderText(QStringLiteral(R"([A-Z]+-\d+)"));
  connect(patternField, &QLineEdit::textChanged, this,
          &TextPatternsDialog::validate);
  table()->setCellWidget(row, NameColumn, nameField);
  table()->setCellWidget(row, PatternColumn, patternField);
}

QVariant TextPatternsDialog::valueAt(int row) const {
  const auto text = [this, row](Column column) {
    const auto* field =
        qobject_cast<QLineEdit*>(table()->cellWidget(row, column));
    return field == nullptr ? QString() : field->text();
  };
  return QVariant::fromValue(
      TextPattern{text(NameColumn).trimmed(), text(PatternColumn)});
}

QVariant TextPatternsDialog::newValue() const {
  return QVariant::fromValue(TextPattern{});
}

void TextPatternsDialog::validate() {
  for (const TextPattern& pattern : patterns()) {
    if (const QRegularExpression expression(pattern.pattern);
        !expression.isValid()) {
      setError(tr("%1 is not valid: %2")
                   .arg(pattern.pattern, expression.errorString()));
      return;
    }
  }
  setError({});
}

}  // namespace qhostty
