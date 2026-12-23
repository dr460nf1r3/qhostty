#include "SearchBar.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>

SearchBar::SearchBar(QWidget* parent)
    : QFrame(parent), m_edit(new QLineEdit(this)), m_count(new QLabel(this)) {
  setObjectName(QStringLiteral("qhostty-search"));
  setFrameShape(QFrame::StyledPanel);
  m_edit->setPlaceholderText(tr("Search"));
  auto* previous = new QPushButton(tr("Previous"), this);
  auto* next = new QPushButton(tr("Next"), this);
  auto* close = new QPushButton(tr("Close"), this);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(6, 4, 6, 4);
  layout->setSpacing(4);
  layout->addWidget(m_edit);
  layout->addWidget(m_count);
  layout->addWidget(previous);
  layout->addWidget(next);
  layout->addWidget(close);

  connect(m_edit, &QLineEdit::textChanged, this, &SearchBar::needleChanged);
  connect(previous, &QPushButton::clicked, this, &SearchBar::previousRequested);
  connect(next, &QPushButton::clicked, this, &SearchBar::nextRequested);
  connect(close, &QPushButton::clicked, this, &SearchBar::closeRequested);
}

void SearchBar::open(const QString& needle) {
  if (!needle.isEmpty()) {
    const QSignalBlocker blocker(m_edit);
    m_edit->setText(needle);
  }
  m_total.reset();
  m_selected.reset();
  updateCount();
  show();
  raise();
  m_edit->setFocus(Qt::ShortcutFocusReason);
  m_edit->selectAll();
}

void SearchBar::setTotal(std::optional<qsizetype> total) {
  m_total = total;
  updateCount();
}

void SearchBar::setSelected(std::optional<qsizetype> index) {
  m_selected = index;
  updateCount();
}

void SearchBar::keyPressEvent(QKeyEvent* event) {
  // The field does not use these keys.
  if (event->key() == Qt::Key_Escape) {
    emit closeRequested();
  } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
    if (event->modifiers().testFlag(Qt::ShiftModifier)) {
      emit previousRequested();
    } else {
      emit nextRequested();
    }
  } else {
    // Keybindings of the terminal still work.
    QFrame::keyPressEvent(event);
  }
}

void SearchBar::updateCount() {
  if (!m_total) {
    m_count->clear();
  } else if (m_selected) {
    m_count->setText(tr("%1/%2").arg(*m_selected + 1).arg(*m_total));
  } else {
    m_count->setText(tr("–/%1").arg(*m_total));
  }
}
