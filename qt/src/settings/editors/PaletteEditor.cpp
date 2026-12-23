#include "settings/editors/PaletteEditor.h"

#include <QColorDialog>
#include <QContextMenuEvent>
#include <QGridLayout>
#include <QPushButton>

#include <optional>

namespace qhostty {
namespace {

constexpr int basicColors = 16;
constexpr int columns = 8;

struct PaletteEntry {
  int index = 0;
  QString color;
};

// Ghostty also accepts forms that this editor does not show, for example
// quotes.
std::optional<PaletteEntry> parseEntry(const QString& entry) {
  const qsizetype separator = entry.indexOf(u'=');
  bool valid = false;
  // Base 0 also reads hexadecimal numbers.
  const int index = entry.left(separator).trimmed().toInt(&valid, 0);
  if (separator < 0 || !valid) {
    return std::nullopt;
  }
  return PaletteEntry{index, entry.mid(separator + 1).trimmed()};
}

}  // namespace

PaletteEditor::PaletteEditor(QWidget* parent) : ValueEditor(parent) {
  auto* grid = new QGridLayout(this);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setSpacing(4);
  for (int index = 0; index < basicColors; ++index) {
    auto* button = new QPushButton(QString::number(index), this);
    button->setFixedSize(40, 28);
    button->installEventFilter(this);
    grid->addWidget(button, index / columns, index % columns);
    m_buttons.append(button);
    connect(button, &QPushButton::clicked, this, [this, index] {
      auto* dialog = new QColorDialog(color(index), this);
      dialog->setAttribute(Qt::WA_DeleteOnClose);
      dialog->setWindowTitle(tr("Palette color %1").arg(index));
      connect(
          dialog, &QColorDialog::colorSelected, this,
          [this, index](const QColor& selected) { setColor(index, selected); });
      dialog->open();
    });
  }
  grid->setColumnStretch(columns, 1);
}

bool PaletteEditor::eventFilter(QObject* watched, QEvent* event) {
  // A right click removes the user's color, so the theme's applies again.
  if (event->type() == QEvent::ContextMenu) {
    const int index = static_cast<int>(
        m_buttons.indexOf(qobject_cast<QPushButton*>(watched)));
    if (index >= 0 && m_user.remove(index) > 0) {
      updateButtons();
      emit changed();
    }
    return true;
  }
  return ValueEditor::eventFilter(watched, event);
}

QStringList PaletteEditor::values() const {
  QStringList result = m_unknown;
  for (auto it = m_user.cbegin(); it != m_user.cend(); ++it) {
    result.append(QStringLiteral("%1=%2").arg(it.key()).arg(it.value()));
  }
  return result;
}

void PaletteEditor::setValues(const QStringList& values) {
  m_user.clear();
  m_unknown.clear();
  for (const QString& value : values) {
    if (const std::optional<PaletteEntry> entry = parseEntry(value)) {
      m_user.insert(entry->index, entry->color);
    } else {
      m_unknown.append(value);
    }
  }
  updateButtons();
}

void PaletteEditor::setReference(const QStringList& values) {
  m_reference.clear();
  for (const QString& value : values) {
    if (const std::optional<PaletteEntry> entry = parseEntry(value)) {
      m_reference.insert(entry->index, entry->color);
    }
  }
  updateButtons();
}

QColor PaletteEditor::color(int index) const {
  return QColor(m_user.value(index, m_reference.value(index)));
}

void PaletteEditor::setColor(int index, const QColor& color) {
  m_user.insert(index, color.name());
  updateButtons();
  emit changed();
}

void PaletteEditor::updateButtons() {
  for (int index = 0; index < m_buttons.size(); ++index) {
    QPushButton* button = m_buttons.at(index);
    const bool own = m_user.contains(index);
    const QColor shown = color(index);
    const QColor text = shown.lightnessF() > 0.5 ? Qt::black : Qt::white;
    button->setStyleSheet(
        shown.isValid()
            ? QStringLiteral("background: %1; color: %2; %3")
                  .arg(shown.name(), text.name(),
                       own ? QStringLiteral("font-weight: bold;") : QString())
            : QString());
    button->setToolTip(
        own ? tr("Your color %1. Right-click to remove it.").arg(shown.name())
            : tr("Current color %1").arg(shown.name()));
  }
}

}  // namespace qhostty
