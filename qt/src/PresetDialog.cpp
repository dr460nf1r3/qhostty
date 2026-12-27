#include "PresetDialog.h"

#include "ContainerRuntime.h"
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
      m_browse(new QPushButton(
          QIcon::fromTheme(QStringLiteral("document-open-folder")),
          tr("Browse…"),
          m_form)),
      m_container(new QComboBox(m_form)),
      m_user(new QLineEdit(m_form)),
      m_color(new QComboBox(m_form)),
      m_shortcut(new QKeySequenceEdit(m_form)),
      m_rowButtons(tr("Remove"), tr("Up"), tr("Down"), this),
      m_containers(new ContainerList(this)) {
  setWindowTitle(tr("Presets"));
  resize(680, 400);
  m_name->setObjectName(QStringLiteral("qhostty-preset-name"));
  m_rowButtons.remove->setObjectName(QStringLiteral("qhostty-preset-remove"));
  m_rowButtons.up->setObjectName(QStringLiteral("qhostty-preset-up"));
  m_command->setObjectName(QStringLiteral("qhostty-preset-command"));
  m_directory->setObjectName(QStringLiteral("qhostty-preset-directory"));

  m_command->setPlaceholderText(tr("Shell"));
  m_command->setToolTip(
      tr("With a command, the tab stays open after the command ends."));
  m_container->setObjectName(QStringLiteral("qhostty-preset-container"));
  m_container->setToolTip(
      tr("Opens the shell or the command in this container. Only containers "
         "that run are shown, and those of Distrobox and Toolbox."));
  // A long name does not make the window wider.
  m_container->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  m_user->setObjectName(QStringLiteral("qhostty-preset-user"));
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

  auto* directoryRow = new QHBoxLayout();
  directoryRow->addWidget(m_directory, 1);
  directoryRow->addWidget(m_browse);
  auto* form = new QFormLayout(m_form);
  form->addRow(tr("Name:"), m_name);
  form->addRow(tr("Command:"), m_command);
  form->addRow(tr("Folder:"), directoryRow);
  form->addRow(tr("Container:"), m_container);
  form->addRow(tr("User:"), m_user);
  form->addRow(tr("Tab color:"), m_color);
  form->addRow(tr("Shortcut:"), m_shortcut);

  auto* addButton = new QPushButton(
      QIcon::fromTheme(QStringLiteral("list-add")), tr("Add"), this);
  addButton->setObjectName(QStringLiteral("qhostty-preset-add"));
  auto* listButtons = new QHBoxLayout();
  for (QPushButton* button :
       {addButton, m_rowButtons.remove, m_rowButtons.up, m_rowButtons.down}) {
    button->setAutoDefault(false);
    listButtons->addWidget(button);
  }
  m_browse->setAutoDefault(false);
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
  connect(m_rowButtons.remove, &QPushButton::clicked, this,
          &PresetDialog::remove);
  connect(m_rowButtons.up, &QPushButton::clicked, this, [this]() { move(-1); });
  connect(m_rowButtons.down, &QPushButton::clicked, this,
          [this]() { move(1); });
  connect(m_browse, &QPushButton::clicked, this, [this]() {
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Folder"), m_directory->text());
    if (!directory.isEmpty()) {
      m_directory->setText(directory);
    }
  });
  connect(m_list, &QListWidget::currentRowChanged, this,
          &PresetDialog::showCurrent);
  for (QLineEdit* edit : {m_name, m_command, m_directory, m_user}) {
    connect(edit, &QLineEdit::textChanged, this, &PresetDialog::storeCurrent);
  }
  connect(m_color, &QComboBox::currentIndexChanged, this,
          &PresetDialog::storeCurrent);
  connect(m_container, &QComboBox::currentIndexChanged, this, [this] {
    storeCurrent();
    updateContainerFields();
  });
  connect(m_containers, &ContainerList::changed, this,
          &PresetDialog::fillContainers);
  connect(m_shortcut, &QKeySequenceEdit::keySequenceChanged, this,
          &PresetDialog::storeShortcut);

  m_list->setCurrentRow(0);
  showCurrent();
  m_containers->refresh();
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
    const QSignalBlocker user(m_user);
    const QSignalBlocker color(m_color);
    const QSignalBlocker shortcut(m_shortcut);
    m_name->setText(preset.name);
    m_command->setText(preset.command);
    m_directory->setText(preset.directory);
    m_shortcut->setKeySequence(preset.shortcut);
    m_user->setText(preset.user);
    m_color->setCurrentIndex((std::max)(
        0, m_color->findData(QVariant::fromValue(preset.colorRole))));
  }
  fillContainers();
  m_form->setEnabled(row >= 0);
  m_rowButtons.update(row, m_list->count());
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
  preset.container = Container::fromId(m_container->currentData().toString());
  preset.user = m_user->text().trimmed();
  preset.colorRole = m_color->currentData().value<TabColorRole>();
  m_list->item(row)->setText(m_name->text());
}

void PresetDialog::fillContainers() {
  QList<Container> containers = m_containers->containers();
  const std::optional<Container> current =
      m_presets.value(m_list->currentRow()).container;
  if (current && !containers.contains(*current)) {
    containers.append(*current);
  }
  const QSignalBlocker blocker(m_container);
  m_container->clear();
  m_container->addItem(tr("None"));
  for (const Container& container : containers) {
    m_container->addItem(container.displayName(), container.id());
    if (container == current) {
      m_container->setCurrentIndex(m_container->count() - 1);
    }
  }
  updateContainerFields();
}

void PresetDialog::updateContainerFields() {
  const std::optional<Container> container =
      Container::fromId(m_container->currentData().toString());
  const bool hasOwnHome = container && !container->runtime->sharesHome();
  m_user->setEnabled(hasOwnHome);
  // It shows the folders of this computer.
  m_browse->setEnabled(!hasOwnHome);
  m_directory->setPlaceholderText(hasOwnHome ? tr("Default of the container")
                                             : tr("Folder of the current tab"));
  m_user->setPlaceholderText(hasOwnHome  ? tr("Default of the container")
                             : container ? tr("Your user")
                                         : QString());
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
