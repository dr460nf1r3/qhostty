#include "TextPicker.h"

#include "DropText.h"
#include "TerminalProcess.h"
#include "TerminalWidget.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QPointer>
#include <QUrl>

namespace {

QString keyText(const QKeySequence& key) {
  return key.toString(QKeySequence::NativeText);
}

// The files on the screen of an SSH client are not on this computer.
QString localDirectory(const TerminalWidget* terminal) {
  return qhostty::foregroundPlace(terminal->surface()).host.isEmpty()
             ? terminal->currentDirectory()
             : QString();
}

}  // namespace

TextPicker::TextPicker(TerminalWidget* source, QWidget* parent)
    : SearchPopup(source, parent),
      m_texts(qhostty::screenTexts(source->surface(),
                                   localDirectory(source),
                                   qhostty::loadTextPatterns())) {
  setObjectName(QStringLiteral("qhostty-text-picker"));
  setAccessibleName(tr("Pick Link or Text"));
  searchField()->setPlaceholderText(
      tr("Search links, files, hashes and addresses on the screen"));
  refresh();
}

void TextPicker::addRows(const QString& text) {
  for (qsizetype index = 0; index < m_texts.size(); ++index) {
    const qhostty::ScreenText& entry = m_texts.at(index);
    if (entry.text.contains(text, Qt::CaseInsensitive) ||
        entry.kind.startsWith(text, Qt::CaseInsensitive)) {
      addRow({index, entry.text, entry.kind, entry.text},
             QIcon::fromTheme(entry.icon));
    }
  }
}

QString TextPicker::description(qsizetype index) const {
  if (m_texts.isEmpty()) {
    return tr("There is no link, file, hash or address on the screen.");
  }
  if (index < 0) {
    return tr("No text matches.");
  }
  const QString copy = keyText(QKeySequence::Copy);
  return m_texts.at(index).opens
             ? tr("Enter opens it. %1 inserts it. %2 copies it.")
                   .arg(keyText(Qt::CTRL | Qt::Key_Return), copy)
             : tr("Enter inserts it. %1 copies it.").arg(copy);
}

void TextPicker::execute(qsizetype index) {
  const qhostty::ScreenText entry = m_texts.value(index);
  if (!entry.opens) {
    insert(index);
    return;
  }
  const QPointer<TerminalWidget> terminal = source();
  close();
  if (terminal != nullptr) {
    terminal->openLink(entry.text);
  }
}

void TextPicker::insert(qsizetype index) {
  const QPointer<TerminalWidget> terminal = source();
  const qhostty::ScreenText entry = m_texts.value(index);
  close();
  if (terminal == nullptr || entry.text.isEmpty()) {
    return;
  }
  const bool isFile = entry.opens && QUrl(entry.text).scheme().isEmpty();
  terminal->pasteText(isFile ? ghosttyShellEscape(entry.text) : entry.text);
}

bool TextPicker::eventFilter(QObject* watched, QEvent* event) {
  if (watched == searchField() && event->type() == QEvent::KeyPress &&
      currentIndex() >= 0) {
    const auto* key = static_cast<QKeyEvent*>(event);
    if (key->matches(QKeySequence::Copy) && !searchField()->hasSelectedText()) {
      QGuiApplication::clipboard()->setText(m_texts.at(currentIndex()).text);
      close();
      return true;
    }
    const bool isReturn =
        key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
    if (isReturn && key->modifiers().testFlag(Qt::ControlModifier)) {
      insert(currentIndex());
      return true;
    }
  }
  return SearchPopup::eventFilter(watched, event);
}
