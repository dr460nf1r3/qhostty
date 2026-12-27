#include "TabTitleDialog.h"

#include <QCursor>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QVBoxLayout>

#include <array>

namespace qhostty {
namespace {

struct Placeholder {
  const char* text;
  const char* label;
};

constexpr std::array placeholders{
    Placeholder{"%d", QT_TRANSLATE_NOOP("TabTitleDialog", "Folder")},
    Placeholder{"%D",
                QT_TRANSLATE_NOOP("TabTitleDialog", "Folder with Its Path")},
    Placeholder{"%n", QT_TRANSLATE_NOOP("TabTitleDialog", "Program")},
    Placeholder{"%u", QT_TRANSLATE_NOOP("TabTitleDialog", "User")},
    Placeholder{"%h", QT_TRANSLATE_NOOP("TabTitleDialog", "SSH Host")},
    Placeholder{"%c", QT_TRANSLATE_NOOP("TabTitleDialog", "Container")},
    Placeholder{"%w",
                QT_TRANSLATE_NOOP("TabTitleDialog", "Title from the Program")},
};

}  // namespace

TabTitleDialog::TabTitleDialog(const TabTitleFormat& format, QWidget* parent)
    : QDialog(parent) {
  setWindowTitle(tr("Tab Titles"));
  auto* help = new QLabel(
      tr("An empty field shows the title that the program sets. A name that "
         "you give to a tab has priority."),
      this);
  help->setWordWrap(true);
  auto* form = new QFormLayout();
  m_local = addField(form, tr("Tabs:"), format.local);
  m_local->setObjectName(QStringLiteral("qhostty-tab-title-local"));
  m_remote = addField(form, tr("SSH tabs:"), format.remote);
  m_remote->setObjectName(QStringLiteral("qhostty-tab-title-remote"));
  auto* buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  auto* layout = new QVBoxLayout(this);
  layout->addWidget(help);
  layout->addLayout(form);
  layout->addStretch(1);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  resize(480, sizeHint().height());
}

QLineEdit* TabTitleDialog::addField(QFormLayout* form,
                                    const QString& label,
                                    const QString& text) {
  auto* field = new QLineEdit(text, this);
  field->setPlaceholderText(tr("Title from the Program"));
  auto* menu = new QMenu(field);
  for (const Placeholder& placeholder : placeholders) {
    const QString value = QString::fromLatin1(placeholder.text);
    connect(menu->addAction(tr(placeholder.label) + u'\t' + value),
            &QAction::triggered, field,
            [field, value] { field->insert(value); });
  }
  const QAction* insert =
      field->addAction(QIcon::fromTheme(QStringLiteral("list-add")),
                       QLineEdit::TrailingPosition);
  connect(insert, &QAction::triggered, menu,
          [menu] { menu->popup(QCursor::pos()); });
  form->addRow(label, field);
  return field;
}

TabTitleFormat TabTitleDialog::format() const {
  return {m_local->text().trimmed(), m_remote->text().trimmed()};
}

}  // namespace qhostty
