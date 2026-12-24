#include "settings/OptionEditor.h"

#include "settings/editors/ValueEditor.h"

#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QToolButton>

namespace qhostty {
namespace {

// "font-size" becomes "Font size". The "gtk-" options in the window also
// work in Qhostty.
QString humanize(const QString& key) {
  const QString toolkit = QStringLiteral("gtk-");
  QString result = key.startsWith(toolkit) ? key.sliced(toolkit.size()) : key;
  result.replace(u'-', u' ');
  if (!result.isEmpty()) {
    result[0] = result[0].toUpper();
  }
  return result;
}

}  // namespace

OptionEditor::OptionEditor(const ConfigOption& option, QWidget* parent)
    : QWidget(parent),
      m_option(option),
      m_editor(createValueEditor(option, this)) {
  auto* layout = new QGridLayout(this);
  layout->setContentsMargins(0, 6, 0, 6);
  layout->setHorizontalSpacing(8);
  layout->setColumnStretch(1, 1);

  m_name = new QLabel(label(), this);
  m_name->setToolTip(m_option.key);
  m_name->setMinimumWidth(220);
  m_name->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  layout->addWidget(m_name, 0, 0);

  layout->addWidget(m_editor, 0, 1);
  connect(m_editor, &ValueEditor::changed, this, [this] {
    updateState();
    emit edited();
  });

  auto* help = new QToolButton(this);
  help->setIcon(QIcon::fromTheme(QStringLiteral("help-about")));
  help->setText(QStringLiteral("?"));
  help->setToolTip(tr("Show the documentation"));
  help->setCheckable(true);
  help->setAutoRaise(true);
  layout->addWidget(help, 0, 2, Qt::AlignTop);

  m_reset = new QToolButton(this);
  m_reset->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo")));
  m_reset->setText(tr("Reset"));
  m_reset->setToolTip(tr("Reset to the default value"));
  m_reset->setAutoRaise(true);
  layout->addWidget(m_reset, 0, 3, Qt::AlignTop);
  connect(m_reset, &QToolButton::clicked, this, [this] {
    setValues(m_defaults);
    emit edited();
  });

  m_error = new QLabel(this);
  m_error->setWordWrap(true);
  m_error->setStyleSheet(QStringLiteral("color: palette(highlight);"));
  m_error->hide();
  layout->addWidget(m_error, 1, 1, 1, 3);

  m_note = new QLabel(this);
  m_note->setWordWrap(true);
  m_note->hide();
  layout->addWidget(m_note, 2, 1, 1, 3);
  connect(m_note, &QLabel::linkActivated, this, &OptionEditor::noteActivated);

  m_docs = new QLabel(m_option.docs.trimmed(), this);
  m_docs->setWordWrap(true);
  m_docs->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_docs->setForegroundRole(QPalette::PlaceholderText);
  m_docs->hide();
  layout->addWidget(m_docs, 3, 0, 1, 4);
  connect(help, &QToolButton::toggled, m_docs, &QWidget::setVisible);

  updateState();
}

QString OptionEditor::label() const {
  return humanize(m_option.key);
}

QStringList OptionEditor::values() const {
  return m_editor->values();
}

void OptionEditor::setValues(const QStringList& values) {
  m_editor->setValues(values);
  updateState();
}

void OptionEditor::setDefaults(const QStringList& defaults) {
  m_defaults = defaults;
  updateState();
}

bool OptionEditor::editsFileLines() const {
  return m_editor->editsFileLines();
}

void OptionEditor::setReference(const QStringList& values) {
  m_editor->setReference(values);
}

bool OptionEditor::isDefault() const {
  return values() == m_defaults;
}

void OptionEditor::setError(const QString& error) {
  m_error->setText(error);
  m_error->setVisible(!error.isEmpty());
}

void OptionEditor::setNote(const QString& note) {
  m_note->setText(note);
  m_note->setVisible(!note.isEmpty());
}

bool OptionEditor::matches(const QString& text) const {
  return m_option.key.contains(text, Qt::CaseInsensitive) ||
         label().contains(text, Qt::CaseInsensitive) ||
         m_option.docs.contains(text, Qt::CaseInsensitive);
}

void OptionEditor::updateState() {
  const bool changed = !isDefault();
  QFont font = m_name->font();
  font.setBold(changed);
  m_name->setFont(font);
  m_reset->setEnabled(changed);
}

}  // namespace qhostty
