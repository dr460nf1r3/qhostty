#include "settings/editors/FontStyleEditor.h"

#include <QComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QSignalBlocker>

namespace qhostty {

FontStyleEditor::FontStyleEditor(Disabling disabling, QWidget* parent)
    : ValueEditor(parent),
      m_disabling(disabling),
      m_combo(new QComboBox(this)) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_combo);
  m_combo->setEditable(true);
  m_combo->setInsertPolicy(QComboBox::NoInsert);
  setReference({});
  connect(m_combo, &QComboBox::currentTextChanged, this, &ValueEditor::changed);
}

QStringList FontStyleEditor::values() const {
  const QString text = m_combo->currentText().trimmed();
  const int index = m_combo->findText(text);
  const QString value = index < 0 ? text : m_combo->itemData(index).toString();
  return value.isEmpty() ? QStringList() : QStringList{value};
}

void FontStyleEditor::setValues(const QStringList& values) {
  const QSignalBlocker blocker(this);
  select(values.value(0));
}

void FontStyleEditor::setReference(const QStringList& families) {
  const QSignalBlocker blocker(this);
  const QString value = values().value(0);
  m_combo->clear();
  m_combo->addItem(tr("Default"), QStringLiteral("default"));
  if (m_disabling == Disabling::Allowed) {
    m_combo->addItem(tr("Do not use this style"), QStringLiteral("false"));
  }
  if (const QString family = families.value(0); !family.isEmpty()) {
    const QStringList styles = QFontDatabase::styles(family);
    for (const QString& style : styles) {
      m_combo->addItem(style, style);
      m_combo->setItemData(
          m_combo->count() - 1,
          QFontDatabase::font(family, style, font().pointSize()), Qt::FontRole);
    }
  }
  select(value);
}

void FontStyleEditor::select(const QString& value) {
  const int index = m_combo->findData(value);
  if (index >= 0) {
    m_combo->setCurrentIndex(index);
  } else {
    m_combo->setCurrentText(value);
  }
}

}  // namespace qhostty
