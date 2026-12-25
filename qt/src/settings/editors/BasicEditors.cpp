#include "settings/editors/BasicEditors.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleValidator>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace qhostty {

namespace {

// Enough for a number, a color or a duration.
constexpr int shortTextLength = 18;

QHBoxLayout* setContent(ValueEditor* editor, QWidget* widget) {
  auto* layout = new QHBoxLayout(editor);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(widget);
  return layout;
}

bool isShortText(OptionKind kind) {
  return kind == OptionKind::Int || kind == OptionKind::Float ||
         kind == OptionKind::Color || kind == OptionKind::Duration;
}

QStringList single(const QString& value) {
  return value.isEmpty() ? QStringList() : QStringList{value};
}

QString offName(const QString& flag) {
  return QStringLiteral("no-") + flag;
}

}  // namespace

BoolEditor::BoolEditor(QWidget* parent)
    : ValueEditor(parent), m_box(new QCheckBox(this)) {
  setContent(this, m_box)->addStretch();
  connect(m_box, &QCheckBox::toggled, this, &ValueEditor::changed);
}

QStringList BoolEditor::values() const {
  return {m_box->isChecked() ? QStringLiteral("true")
                             : QStringLiteral("false")};
}

void BoolEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  m_box->setChecked(values.value(0) == QStringLiteral("true"));
}

bool BoolEditor::showName(const QString& name) {
  m_box->setText(name);
  return true;
}

ChoiceEditor::ChoiceEditor(const QStringList& choices,
                           Unset unset,
                           QWidget* parent)
    : ValueEditor(parent), m_combo(new QComboBox(this)) {
  if (unset == Unset::Allowed) {
    m_combo->addItem(tr("(not set)"), QString());
  }
  for (const QString& choice : choices) {
    m_combo->addItem(choice, choice);
  }
  setContent(this, m_combo)->addStretch();
  connect(m_combo, &QComboBox::currentIndexChanged, this,
          &ValueEditor::changed);
}

QStringList ChoiceEditor::values() const {
  return single(m_combo->currentData().toString());
}

void ChoiceEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  const QString value = values.value(0);
  int index = m_combo->findData(value);
  if (index < 0 && !value.isEmpty()) {
    // A value that the schema does not know, for example an alias.
    m_combo->addItem(value, value);
    index = m_combo->count() - 1;
  }
  m_combo->setCurrentIndex((std::max)(index, 0));
}

FlagsEditor::FlagsEditor(const QStringList& names, QWidget* parent)
    : ValueEditor(parent) {
  constexpr int columns = 3;
  auto* grid = new QGridLayout(this);
  grid->setContentsMargins(0, 0, 0, 0);
  for (const QString& name : names) {
    auto* box = new QCheckBox(name, this);
    const int position = static_cast<int>(m_boxes.size());
    grid->addWidget(box, position / columns, position % columns);
    m_boxes.append(box);
    connect(box, &QCheckBox::toggled, this, &ValueEditor::changed);
  }
}

QStringList FlagsEditor::values() const {
  QStringList parts;
  for (const QCheckBox* box : m_boxes) {
    parts.append(box->isChecked() ? box->text() : offName(box->text()));
  }
  return {parts.join(u',')};
}

void FlagsEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  const QStringList parts = values.value(0).split(u',', Qt::SkipEmptyParts);
  for (QCheckBox* box : std::as_const(m_boxes)) {
    box->setChecked(parts.contains(box->text()));
  }
}

IntEditor::IntEditor(int minimum, int maximum, QWidget* parent)
    : ValueEditor(parent), m_box(new QSpinBox(this)) {
  m_box->setRange(minimum, maximum);
  setContent(this, m_box)->addStretch();
  connect(m_box, &QSpinBox::valueChanged, this, &ValueEditor::changed);
}

QStringList IntEditor::values() const {
  return {QString::number(m_box->value())};
}

void IntEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  m_box->setValue(values.value(0).toInt());
}

TextEditor::TextEditor(OptionKind kind, QWidget* parent)
    : ValueEditor(parent), m_edit(new QLineEdit(this)) {
  m_edit->setClearButtonEnabled(true);
  QHBoxLayout* layout = setContent(this, m_edit);
  connect(m_edit, &QLineEdit::textEdited, this, &ValueEditor::changed);
  if (kind == OptionKind::Int) {
    // Some options are larger than an int.
    static const QRegularExpression number(QStringLiteral("-?[0-9]+"));
    m_edit->setValidator(new QRegularExpressionValidator(number, m_edit));
  } else if (kind == OptionKind::Float) {
    auto* validator = new QDoubleValidator(m_edit);
    validator->setLocale(QLocale::c());
    m_edit->setValidator(validator);
  } else if (kind == OptionKind::Color) {
    addColorButton();
  } else if (kind == OptionKind::Path) {
    addPathButton();
  }
  if (isShortText(kind)) {
    m_edit->setMaximumWidth(m_edit->fontMetrics().averageCharWidth() *
                            shortTextLength);
    layout->addStretch();
  }
}

QStringList TextEditor::values() const {
  return single(m_edit->text().trimmed());
}

void TextEditor::setValues(const QStringList& values) {
  m_edit->setText(values.value(0));
}

void TextEditor::pick(const QString& text) {
  m_edit->setText(text);
  emit changed();
}

void TextEditor::addColorButton() {
  constexpr QSize swatch = {32, 16};
  auto* button = new QPushButton(this);
  button->setIconSize(swatch);
  button->setToolTip(tr("Choose a color"));
  layout()->addWidget(button);
  const auto showColor = [button](const QString& text) {
    QPixmap pixmap(button->iconSize());
    const QColor color(text);
    pixmap.fill(color.isValid() ? color : Qt::transparent);
    if (color.isValid()) {
      // Shows the edge of a color like the one of the button.
      QPainter painter(&pixmap);
      painter.setPen(button->palette().color(QPalette::Mid));
      painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
    }
    button->setIcon(QIcon(pixmap));
  };
  showColor(QString());
  connect(m_edit, &QLineEdit::textChanged, button, showColor);
  connect(button, &QPushButton::clicked, this, [this] {
    auto* dialog = new QColorDialog(QColor(m_edit->text()), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QColorDialog::colorSelected, this,
            [this](const QColor& color) { pick(color.name()); });
    dialog->open();
  });
}

void TextEditor::addPathButton() {
  auto* button = new QToolButton(this);
  button->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
  button->setText(QStringLiteral("…"));
  button->setToolTip(tr("Choose a file"));
  layout()->addWidget(button);
  connect(button, &QToolButton::clicked, this, [this] {
    auto* dialog = new QFileDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(QFileDialog::ExistingFile);
    dialog->selectFile(m_edit->text());
    connect(dialog, &QFileDialog::fileSelected, this, &TextEditor::pick);
    dialog->open();
  });
}

LinesEditor::LinesEditor(QWidget* parent)
    : ValueEditor(parent), m_edit(new QPlainTextEdit(this)) {
  constexpr int visibleLines = 3;
  constexpr int frame = 12;
  m_edit->setLineWrapMode(QPlainTextEdit::NoWrap);
  m_edit->setTabChangesFocus(true);
  m_edit->setFixedHeight(m_edit->fontMetrics().lineSpacing() * visibleLines +
                         frame);
  m_edit->setPlaceholderText(tr("One value per line"));
  setContent(this, m_edit);
  connect(m_edit, &QPlainTextEdit::textChanged, this, &ValueEditor::changed);
}

QStringList LinesEditor::values() const {
  QStringList values = m_edit->toPlainText().split(u'\n');
  for (QString& value : values) {
    value = value.trimmed();
  }
  // An empty line between others clears the values before it.
  while (!values.isEmpty() && values.constLast().isEmpty()) {
    values.removeLast();
  }
  return values;
}

void LinesEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  m_edit->setPlainText(values.join(u'\n'));
}

}  // namespace qhostty
