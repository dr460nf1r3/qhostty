#include "LinkPicker.h"

#include "TerminalText.h"
#include "TerminalWidget.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QPointer>
#include <QUrl>

LinkPicker::LinkPicker(TerminalWidget* source, QWidget* parent)
    : SearchPopup(source, parent),
      m_links(qhostty::viewportLinks(source->surface(),
                                     source->currentDirectory())) {
  setObjectName(QStringLiteral("qhostty-link-picker"));
  setAccessibleName(tr("Open Link"));
  searchField()->setPlaceholderText(tr("Search links on the screen"));
  refresh();
}

void LinkPicker::addRows(const QString& text) {
  for (qsizetype index = 0; index < m_links.size(); ++index) {
    const QString& link = m_links.at(index);
    if (link.contains(text, Qt::CaseInsensitive)) {
      const bool isFile = QUrl(link).scheme().isEmpty();
      addRow({index, link, {}, link},
             QIcon::fromTheme(isFile ? QStringLiteral("document-open")
                                     : QStringLiteral("internet-services")));
    }
  }
}

QString LinkPicker::description(qsizetype index) const {
  if (m_links.isEmpty()) {
    return tr("There are no links on the screen.");
  }
  return index < 0 ? tr("No link matches.")
                   : tr("Enter opens the link. %1 copies it.")
                         .arg(QKeySequence(QKeySequence::Copy)
                                  .toString(QKeySequence::NativeText));
}

void LinkPicker::execute(qsizetype index) {
  const QPointer<TerminalWidget> terminal = source();
  const QString link = m_links.value(index);
  close();
  if (terminal != nullptr && !link.isEmpty()) {
    terminal->openLink(link);
  }
}

bool LinkPicker::eventFilter(QObject* watched, QEvent* event) {
  if (watched == searchField() && event->type() == QEvent::KeyPress &&
      static_cast<QKeyEvent*>(event)->matches(QKeySequence::Copy) &&
      !searchField()->hasSelectedText() && currentIndex() >= 0) {
    QGuiApplication::clipboard()->setText(m_links.value(currentIndex()));
    close();
    return true;
  }
  return SearchPopup::eventFilter(watched, event);
}
