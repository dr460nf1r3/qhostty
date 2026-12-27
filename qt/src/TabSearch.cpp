#include "TabSearch.h"

#include "TerminalText.h"
#include "TerminalWidget.h"

#include <QIcon>
#include <QLineEdit>

#include <algorithm>
#include <utility>

namespace {

// Of a search without the spaces around it.
constexpr qsizetype minimumLength = 2;
constexpr int maximumRows = 500;
// How much of a long line comes before the match.
constexpr qsizetype contextLength = 30;

}  // namespace

TabSearch::TabSearch(TerminalWidget* source,
                     const QList<TerminalWidget*>& terminals,
                     QWidget* parent)
    : SearchPopup(source, parent) {
  setObjectName(QStringLiteral("qhostty-tab-search"));
  setAccessibleName(tr("Find in All Tabs"));
  searchField()->setPlaceholderText(tr("Search the text of all tabs"));
  QList<TerminalWidget*> ordered = terminals;
  std::stable_partition(
      ordered.begin(), ordered.end(),
      [source](const TerminalWidget* terminal) { return terminal == source; });
  for (TerminalWidget* terminal : std::as_const(ordered)) {
    const QList<qhostty::TextLine> lines =
        qhostty::textLines(terminal->surface(), qhostty::TextArea::Screen);
    for (auto line = lines.crbegin(); line != lines.crend(); ++line) {
      if (!line->text.isEmpty()) {
        m_lines.append({terminal, line->row, line->text});
      }
    }
  }
  refresh();
}

void TabSearch::addRows(const QString& text) {
  if (text.trimmed().size() < minimumLength) {
    return;
  }
  const QIcon icon = QIcon::fromTheme(QStringLiteral("utilities-terminal"));
  int count = 0;
  for (qsizetype index = 0; index < m_lines.size() && count < maximumRows;
       ++index) {
    const Line& line = m_lines.at(index);
    const qsizetype position = line.text.indexOf(text, 0, Qt::CaseInsensitive);
    if (position < 0 || line.terminal == nullptr) {
      continue;
    }
    ++count;
    QString shown = line.text;
    if (position > 2 * contextLength) {
      shown = u'…' + shown.sliced(position - contextLength);
    }
    addRow({index, shown.simplified(), line.terminal->displayName(),
            line.text.trimmed()},
           icon);
  }
}

QString TabSearch::description(qsizetype index) const {
  if (searchField()->text().trimmed().size() < minimumLength) {
    return tr("Type at least %1 characters.").arg(minimumLength);
  }
  return index < 0 ? tr("No line matches.") : tr("Enter shows the line.");
}

void TabSearch::execute(qsizetype index) {
  const Line line = m_lines.value(index);
  const QString text = searchField()->text();
  close();
  if (line.terminal != nullptr) {
    line.terminal->present();
    line.terminal->showMatch(text, line.row);
  }
}
