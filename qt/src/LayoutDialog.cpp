#include "LayoutDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace qhostty {

LayoutDialog::LayoutDialog(const QStringList& commands,
                           const QStringList& existingNames,
                           QWidget* parent)
    : QDialog(parent),
      m_name(new QLineEdit(this)),
      m_commands(new QCheckBox(tr("Start these commands again:"), this)) {
  setWindowTitle(tr("Save Layout"));
  m_name->setObjectName(QStringLiteral("qhostty-layout-name"));
  // Else the dialog is narrower than its title.
  constexpr int columns = 40;
  m_name->setMinimumWidth(columns * fontMetrics().averageCharWidth());
  auto* nameLabel = new QLabel(tr("Name:"), this);
  nameLabel->setBuddy(m_name);
  auto* list = new QLabel(commands.join(u'\n'), this);
  // A command can look like HTML.
  list->setTextFormat(Qt::PlainText);
  list->setWordWrap(true);
  m_commands->setObjectName(QStringLiteral("qhostty-layout-commands"));
  m_commands->setVisible(!commands.isEmpty());
  list->setVisible(!commands.isEmpty());
  auto* buttons = new QDialogButtonBox(
      QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);

  auto* layout = new QVBoxLayout(this);
  layout->addWidget(nameLabel);
  layout->addWidget(m_name);
  layout->addWidget(m_commands);
  layout->addWidget(list);
  layout->addWidget(buttons);

  QPushButton* save = buttons->button(QDialogButtonBox::Save);
  save->setEnabled(false);
  connect(m_name, &QLineEdit::textChanged, save,
          [this, save, existingNames, text = save->text()] {
            save->setEnabled(!name().isEmpty());
            save->setText(existingNames.contains(name()) ? tr("Replace")
                                                         : text);
          });
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString LayoutDialog::name() const {
  return m_name->text().trimmed();
}

bool LayoutDialog::includesCommands() const {
  return m_commands->isChecked();
}

}  // namespace qhostty
