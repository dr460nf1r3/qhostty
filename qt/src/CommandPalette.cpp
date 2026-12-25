#include "CommandPalette.h"

#include "ActionIcons.h"
#include "ShortcutTranslation.h"
#include "TerminalWidget.h"

#include <QLineEdit>
#include <QTimer>

#include <cstring>
#include <utility>

namespace {
QString copied(const char* value) {
  return value == nullptr ? QString() : QString::fromUtf8(value);
}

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
    : SearchPopup(source, parent) {
  setObjectName(QStringLiteral("qhostty-command-palette"));
  setAccessibleName(tr("Command Palette"));
  searchField()->setPlaceholderText(tr("Search commands"));
  load(config, terminals);
  refresh();
}

int CommandPalette::entryCount() const {
  return static_cast<int>(m_entries.size());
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

void CommandPalette::addRows(const QString& text) {
  for (qsizetype index = 0; index < m_entries.size(); ++index) {
    const Entry& entry = m_entries.at(index);
    if (entry.actionKey.contains(text, Qt::CaseInsensitive) ||
        entry.title.contains(text, Qt::CaseInsensitive) ||
        entry.description.contains(text, Qt::CaseInsensitive)) {
      addRow({index, entry.title.isEmpty() ? entry.actionKey : entry.title,
              entry.shortcut, entry.action},
             entry.icon);
    }
  }
}

QString CommandPalette::description(qsizetype index) const {
  return index < 0 ? QString() : m_entries.at(index).description;
}

void CommandPalette::execute(qsizetype index) {
  const Entry entry = m_entries.at(index);
  const QPointer<TerminalWidget> terminal = source();
  close();
  if (entry.focusTarget != nullptr) {
    entry.focusTarget->present();
  } else if (terminal != nullptr) {
    QTimer::singleShot(0, terminal, [terminal, action = entry.action] {
      terminal->runBindingAction(action);
    });
  }
}
