#include "SearchBar.h"

#include "OverlayStyle.h"
#include "TabColors.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QSignalBlocker>
#include <QToolButton>

SearchBar::SearchBar(QWidget* parent)
    : QFrame(parent), m_edit(new QLineEdit(this)), m_count(new QLabel(this)) {
  setObjectName(QStringLiteral("qhostty-search"));
  setFrameShape(QFrame::StyledPanel);
  // The match count is not readable on the terminal.
  setAutoFillBackground(true);
  m_edit->setPlaceholderText(tr("Search"));
  m_edit->setClearButtonEnabled(true);
  m_edit->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                    QLineEdit::LeadingPosition);
  const auto createButton = [this](const QString& icon, const QString& text) {
    auto* button = new QToolButton(this);
    button->setAutoRaise(true);
    button->setIcon(QIcon::fromTheme(icon));
    // Shows if the icon theme does not have the icon.
    button->setText(text);
    button->setToolTip(text);
    return button;
  };
  auto* previous = createButton(QStringLiteral("go-up"), tr("Previous"));
  auto* next = createButton(QStringLiteral("go-down"), tr("Next"));
  auto* close = createButton(QStringLiteral("dialog-close"), tr("Close"));

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(6, 4, 6, 4);
  layout->setSpacing(4);
  layout->addWidget(m_edit);
  layout->addWidget(m_count);
  layout->addWidget(previous);
  layout->addWidget(next);
  layout->addWidget(close);

  connect(m_edit, &QLineEdit::textChanged, this, &SearchBar::needleChanged);
  connect(previous, &QToolButton::clicked, this, &SearchBar::previousRequested);
  connect(next, &QToolButton::clicked, this, &SearchBar::nextRequested);
  connect(close, &QToolButton::clicked, this, &SearchBar::closeRequested);
}

void SearchBar::open(const QString& needle) {
  // Ghostty reports the matches only once for the same text.
  const bool starts =
      isHidden() || (!needle.isEmpty() && needle != m_edit->text());
  if (!needle.isEmpty()) {
    const QSignalBlocker blocker(m_edit);
    m_edit->setText(needle);
  }
  if (starts) {
    m_total.reset();
    m_selected.reset();
    updateCount();
  }
  if (isHidden()) {
    qhostty::fadeIn(this);
  }
  raise();
  m_edit->setFocus(Qt::ShortcutFocusReason);
  m_edit->selectAll();
  if (starts && !m_edit->text().isEmpty()) {
    emit needleChanged(m_edit->text());
  }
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
  // The field does not use these keys. The parent is the terminal, so it must
  // not get them.
  event->accept();
  if (event->key() == Qt::Key_Escape) {
    emit closeRequested();
  } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
    if (event->modifiers().testFlag(Qt::ShiftModifier)) {
      emit previousRequested();
    } else {
      emit nextRequested();
    }
  } else if (event->key() == Qt::Key_V &&
             event->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
    // The terminal pastes with this key, and QLineEdit does not know it.
    m_edit->paste();
  } else {
    emit unusedKeyPressed(event);
  }
}

void SearchBar::keyReleaseEvent(QKeyEvent* event) {
  event->accept();
}

void SearchBar::updateCount() {
  updateColors();
  if (!m_total || m_edit->text().isEmpty()) {
    m_count->clear();
  } else if (*m_total == 0) {
    m_count->setText(tr("No matches"));
  } else if (m_selected) {
    m_count->setText(tr("%1/%2").arg(*m_selected + 1).arg(*m_total));
  } else {
    m_count->setText(tr("–/%1").arg(*m_total));
  }
}

void SearchBar::updateColors() {
  constexpr float errorShare = 0.3F;
  QPalette colors = palette();
  if (m_total == 0 && !m_edit->text().isEmpty()) {
    const QColor base = colors.color(QPalette::Base);
    const QColor error = qhostty::errorColor();
    const auto mix = [](float from, float to) {
      return from + ((to - from) * errorShare);
    };
    colors.setColor(QPalette::Base,
                    QColor::fromRgbF(mix(base.redF(), error.redF()),
                                     mix(base.greenF(), error.greenF()),
                                     mix(base.blueF(), error.blueF())));
  }
  m_edit->setPalette(colors);
}

void SearchBar::changeEvent(QEvent* event) {
  QFrame::changeEvent(event);
  if (event->type() == QEvent::PaletteChange) {
    updateColors();
  }
}
