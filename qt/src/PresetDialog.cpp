#include "PresetDialog.h"

#include "TabColors.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace qhostty {

PresetDialog::PresetDialog(const QList<Preset>& presets, QWidget* parent)
    : QDialog(parent),
      m_presets(presets),
      m_list(new QListWidget(this)),
      m_form(new QWidget(this)),
      m_name(new QLineEdit(m_form)),
      m_command(new QLineEdit(m_form)),
      m_directory(new QLineEdit(m_form)),
      m_color(new QComboBox(m_form)),
      m_shortcut(new QKeySequenceEdit(m_form)),
      m_remove(new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")),
                               tr("Remove"),
                               this)),
      m_up(new QPushButton(QIcon::fromTheme(QStringLiteral("go-up")),
                           tr("Up"),
                           this)),
      m_down(new QPushButton(QIcon::fromTheme(QStringLiteral("go-down")),
                             tr("Down"),
                             this)) {
  setWindowTitle(tr("Presets"));
  resize(680, 360);
  m_name->setObjectName(QStringLiteral("qhostty-preset-name"));
  m_remove->setObjectName(QStringLiteral("qhostty-preset-remove"));
  m_up->setObjectName(QStringLiteral("qhostty-preset-up"));
  m_command->setObjectName(QStringLiteral("qhostty-preset-command"));
  m_directory->setObjectName(QStringLiteral("qhostty-preset-directory"));

  m_command->setPlaceholderText(tr("Shell"));
  m_command->setToolTip(
      tr("With a command, the tab stays open after the command ends."));
  m_directory->setPlaceholderText(tr("Folder of the current tab"));
  m_color->addItem(tr("None"), QVariant::fromValue(TabColorRole::None));
  for (const TabColorRole role : tabColorRoles()) {
    m_color->addItem(tabColorIcon(role), tabColorLabel(role),
                     QVariant::fromValue(role));
  }

  m_shortcut->setObjectName(QStringLiteral("qhostty-preset-shortcut"));
  m_shortcut->setMaximumSequenceLength(1);
  m_shortcut->setClearButtonEnabled(true);
  m_shortcut->setToolTip(
      tr("Use a function key, or a key with Ctrl, Alt or Meta. The shortcut "
         "replaces a keybind of Ghostty with the same keys."));

  auto* browse =
      new QPushButton(QIcon::fromTheme(QStringLiteral("document-open-folder")),
                      tr("Browse…"), m_form);
  auto* directoryRow = new QHBoxLayout();
  directoryRow->addWidget(m_directory, 1);
  directoryRow->addWidget(browse);
  auto* form = new QFormLayout(m_form);
  form->addRow(tr("Name:"), m_name);
  form->addRow(tr("Command:"), m_command);
  form->addRow(tr("Folder:"), directoryRow);
  form->addRow(tr("Tab color:"), m_color);
  form->addRow(tr("Shortcut:"), m_shortcut);

  auto* addButton = new QPushButton(
      QIcon::fromTheme(QStringLiteral("list-add")), tr("Add"), this);
  addButton->setObjectName(QStringLiteral("qhostty-preset-add"));
  auto* listButtons = new QHBoxLayout();
  for (QPushButton* button : {addButton, m_remove, m_up, m_down}) {
    button->setAutoDefault(false);
    listButtons->addWidget(button);
  }
  browse->setAutoDefault(false);
  auto* left = new QVBoxLayout();
  left->addWidget(m_list, 1);
  left->addLayout(listButtons);
  auto* columns = new QHBoxLayout();
  columns->addLayout(left, 1);
  columns->addWidget(m_form, 1);
  auto* buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  auto* layout = new QVBoxLayout(this);
  layout->addLayout(columns, 1);
  layout->addWidget(buttons);

  for (const Preset& preset : m_presets) {
    m_list->addItem(preset.name);
  }

  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(addButton, &QPushButton::clicked, this, &PresetDialog::add);
  connect(m_remove, &QPushButton::clicked, this, &PresetDialog::remove);
  connect(m_up, &QPushButton::clicked, this, [this]() { move(-1); });
  connect(m_down, &QPushButton::clicked, this, [this]() { move(1); });
  connect(browse, &QPushButton::clicked, this, [this]() {
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Folder"), m_directory->text());
    if (!directory.isEmpty()) {
      m_directory->setText(directory);
    }
  });
  connect(m_list, &QListWidget::currentRowChanged, this,
          &PresetDialog::showCurrent);
  for (QLineEdit* edit : {m_name, m_command, m_directory}) {
    connect(edit, &QLineEdit::textChanged, this, &PresetDialog::storeCurrent);
  }
  connect(m_color, &QComboBox::currentIndexChanged, this,
          &PresetDialog::storeCurrent);
  connect(m_shortcut, &QKeySequenceEdit::keySequenceChanged, this,
          &PresetDialog::storeShortcut);

  m_list->setCurrentRow(0);
  showCurrent();
}

QList<Preset> PresetDialog::presets() const {
  QList<Preset> result;
  for (const Preset& preset : m_presets) {
    if (!preset.name.trimmed().isEmpty()) {
      result.append(preset);
    }
  }
  return result;
}

void PresetDialog::add() {
  m_presets.append({tr("New Preset"), {}, {}, TabColorRole::None});
  m_list->addItem(m_presets.constLast().name);
  m_list->setCurrentRow(m_list->count() - 1);
  m_name->setFocus();
  m_name->selectAll();
}

void PresetDialog::remove() {
  const int row = m_list->currentRow();
  if (row < 0) {
    return;
  }
  m_presets.removeAt(row);
  {
    const QSignalBlocker blocker(m_list);
    delete m_list->takeItem(row);
  }
  showCurrent();
}

void PresetDialog::move(int offset) {
  const int from = m_list->currentRow();
  const int to = from + offset;
  if (from < 0 || to < 0 || to >= m_presets.size()) {
    return;
  }
  m_presets.move(from, to);
  {
    const QSignalBlocker blocker(m_list);
    m_list->insertItem(to, m_list->takeItem(from));
    m_list->setCurrentRow(to);
  }
  showCurrent();
}

void PresetDialog::showCurrent() {
  const int row = m_list->currentRow();
  const Preset preset = m_presets.value(row);
  {
    const QSignalBlocker name(m_name);
    const QSignalBlocker command(m_command);
    const QSignalBlocker directory(m_directory);
    const QSignalBlocker color(m_color);
    const QSignalBlocker shortcut(m_shortcut);
    m_name->setText(preset.name);
    m_command->setText(preset.command);
    m_directory->setText(preset.directory);
    m_shortcut->setKeySequence(preset.shortcut);
    m_color->setCurrentIndex((std::max)(
        0, m_color->findData(QVariant::fromValue(preset.colorRole))));
  }
  m_form->setEnabled(row >= 0);
  m_remove->setEnabled(row >= 0);
  m_up->setEnabled(row > 0);
  m_down->setEnabled(row >= 0 && row + 1 < m_presets.size());
}

void PresetDialog::storeCurrent() {
  const int row = m_list->currentRow();
  if (row < 0) {
    return;
  }
  Preset& preset = m_presets[row];
  preset.name = m_name->text();
  preset.command = m_command->text().trimmed();
  preset.directory = m_directory->text().trimmed();
  preset.colorRole = m_color->currentData().value<TabColorRole>();
  m_list->item(row)->setText(m_name->text());
}

void PresetDialog::storeShortcut() {
  const int row = m_list->currentRow();
  if (row < 0) {
    return;
  }
  const QKeySequence shortcut = m_shortcut->keySequence();
  if (!shortcut.isEmpty() && !isPresetShortcut(shortcut)) {
    m_shortcut->clear();
    return;
  }
  // Qt runs none of two equal shortcuts, so the last one wins.
  if (!shortcut.isEmpty()) {
    for (Preset& preset : m_presets) {
      if (preset.shortcut == shortcut) {
        preset.shortcut = {};
      }
    }
  }
  m_presets[row].shortcut = shortcut;
}

}  // namespace qhostty
