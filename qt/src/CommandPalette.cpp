#include "CommandPalette.h"

#include "ActionIcons.h"
#include "ShortcutTranslation.h"
#include "TerminalWidget.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cstring>

namespace {
QString copied(const char* value) {
  return value == nullptr ? QString() : QString::fromUtf8(value);
}

enum Column : int {
  TitleColumn,
  ShortcutColumn,
  ColumnCount,
};

bool supportedCommand(const QString& actionKey) {
  return actionKey != QStringLiteral("toggle_secure_input") &&
         actionKey != QStringLiteral("check_for_updates") &&
         actionKey != QStringLiteral("show_gtk_inspector");
}
}  // namespace

CommandPalette::CommandPalette(ghostty_config_t config,
                               TerminalWidget* source,
                               const QList<TerminalWidget*>& terminals,
                               QWidget* parent)
    : QDialog(parent),
      m_source(source),
      m_search(new QLineEdit(this)),
      m_list(new QTreeWidget(this)),
      m_description(new QLabel(this)) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  setWindowTitle(tr("Command Palette"));
  setModal(false);
  resize(620, 480);

  auto* layout = new QVBoxLayout(this);
  m_search->setPlaceholderText(tr("Search commands"));
  m_search->setClearButtonEnabled(true);
  m_search->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                      QLineEdit::LeadingPosition);
  m_search->installEventFilter(this);
  m_list->setColumnCount(ColumnCount);
  m_list->setHeaderHidden(true);
  m_list->setRootIsDecorated(false);
  m_list->setUniformRowHeights(true);
  m_list->header()->setStretchLastSection(false);
  m_list->header()->setSectionResizeMode(TitleColumn, QHeaderView::Stretch);
  m_list->header()->setSectionResizeMode(ShortcutColumn,
                                         QHeaderView::ResizeToContents);
  m_description->setWordWrap(true);
  m_description->setTextInteractionFlags(Qt::TextSelectableByMouse);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
  auto* run = buttons->addButton(tr("Run"), QDialogButtonBox::AcceptRole);
  run->setIcon(QIcon::fromTheme(QStringLiteral("system-run")));
  layout->addWidget(m_search);
  layout->addWidget(m_list, 1);
  layout->addWidget(m_description);
  layout->addWidget(buttons);

  load(config, terminals);
  connect(m_search, &QLineEdit::textChanged, this, &CommandPalette::filter);
  connect(m_list, &QTreeWidget::currentItemChanged, this,
          [this](QTreeWidgetItem* current) { select(current); });
  connect(m_list, &QTreeWidget::itemActivated, this, &CommandPalette::execute);
  connect(run, &QPushButton::clicked, this,
          [this]() { execute(m_list->currentItem()); });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  filter({});
  m_search->setFocus(Qt::ShortcutFocusReason);
}

int CommandPalette::entryCount() const {
  return static_cast<int>(m_entries.size());
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event) {
  if (watched == m_search && event->type() == QEvent::KeyPress) {
    switch (static_cast<QKeyEvent*>(event)->key()) {
      case Qt::Key_Up:
      case Qt::Key_Down:
      case Qt::Key_PageUp:
      case Qt::Key_PageDown:
        QCoreApplication::sendEvent(m_list, event);
        return true;
      default:
        break;
    }
  }
  return QDialog::eventFilter(watched, event);
}

void CommandPalette::load(ghostty_config_t config,
                          const QList<TerminalWidget*>& terminals) {
  ghostty_config_command_list_s list = {};
  if (config != nullptr &&
      ghostty_config_get(config, &list, "command-palette-entry",
                         std::strlen("command-palette-entry"))) {
    m_entries.reserve(static_cast<qsizetype>(list.len) + terminals.size());
    for (size_t index = 0; index < list.len; ++index) {
      const ghostty_command_s& command = list.commands[index];
      Entry entry{copied(command.action_key),
                  copied(command.action),
                  copied(command.title),
                  copied(command.description),
                  {},
                  {},
                  nullptr};
      if (supportedCommand(entry.actionKey) && !entry.action.isEmpty()) {
        entry.icon = qhostty::iconForAction(entry.action);
        entry.shortcut = qhostty::shortcutForAction(config, entry.action)
                             .toString(QKeySequence::NativeText);
        m_entries.append(std::move(entry));
      }
    }
  }

  int surfaceNumber = 1;
  for (TerminalWidget* terminal : terminals) {
    if (terminal == nullptr) {
      continue;
    }
    Entry entry;
    entry.actionKey = QStringLiteral("qhostty_focus_surface");
    entry.title = terminal->title().isEmpty()
                      ? tr("Focus terminal %1").arg(surfaceNumber)
                      : tr("Focus %1").arg(terminal->title());
    entry.description = tr("Move keyboard focus to this terminal surface.");
    entry.icon =
        QIcon::fromTheme(QStringLiteral("utilities-terminal-symbolic"));
    entry.focusTarget = terminal;
    m_entries.append(std::move(entry));
    ++surfaceNumber;
  }
}

void CommandPalette::filter(const QString& text) {
  // Keeps the titles aligned if a command has no icon.
  const int size =
      style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this);
  QPixmap blank(size, size);
  blank.fill(Qt::transparent);
  m_list->clear();
  for (qsizetype index = 0; index < m_entries.size(); ++index) {
    const Entry& entry = m_entries.at(index);
    const bool matches = text.isEmpty() ||
                         entry.actionKey.contains(text, Qt::CaseInsensitive) ||
                         entry.title.contains(text, Qt::CaseInsensitive) ||
                         entry.description.contains(text, Qt::CaseInsensitive);
    if (!matches) {
      continue;
    }
    auto* item = new QTreeWidgetItem(
        m_list, {entry.title.isEmpty() ? entry.actionKey : entry.title,
                 entry.shortcut});
    item->setIcon(TitleColumn, entry.icon.isNull() ? QIcon(blank) : entry.icon);
    item->setTextAlignment(ShortcutColumn, Qt::AlignRight | Qt::AlignVCenter);
    item->setData(TitleColumn, Qt::UserRole, index);
    item->setToolTip(TitleColumn, entry.action);
  }
  if (m_list->topLevelItemCount() > 0) {
    m_list->setCurrentItem(m_list->topLevelItem(0));
  } else {
    m_description->clear();
  }
}

void CommandPalette::select(QTreeWidgetItem* item) {
  if (item == nullptr) {
    m_description->clear();
    return;
  }
  const qsizetype index = item->data(TitleColumn, Qt::UserRole).toLongLong();
  m_description->setText(index >= 0 && index < m_entries.size()
                             ? m_entries.at(index).description
                             : QString());
}

void CommandPalette::execute(QTreeWidgetItem* item) {
  if (item == nullptr) {
    return;
  }
  const qsizetype index = item->data(TitleColumn, Qt::UserRole).toLongLong();
  if (index < 0 || index >= m_entries.size()) {
    return;
  }
  const Entry entry = m_entries.at(index);
  accept();
  if (entry.focusTarget != nullptr) {
    entry.focusTarget->present();
  } else if (m_source != nullptr) {
    QPointer<TerminalWidget> source = m_source;
    QTimer::singleShot(0, source, [source, action = entry.action]() {
      if (source != nullptr) {
        source->runBindingAction(action);
      }
    });
  }
}
