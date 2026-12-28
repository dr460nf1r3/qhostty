#include "SplitPane.h"

#include "TerminalWidget.h"
#include "TextLimit.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr int titleMargin = 6;
}  // namespace

SplitHeader::SplitHeader(QWidget* parent)
    : QWidget(parent),
      m_zoom(addButton(QStringLiteral("qhostty-split-header-zoom"))),
      m_close(addButton(QStringLiteral("qhostty-split-header-close"))) {
  setObjectName(QStringLiteral("qhostty-split-header"));
  setAutoFillBackground(true);
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addStretch(1);
  layout->addWidget(m_zoom);
  layout->addWidget(m_close);
  m_close->setIcon(QIcon::fromTheme(
      QStringLiteral("window-close"),
      style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, this)));
  m_close->setToolTip(tr("Close Split"));
  m_close->setAccessibleName(tr("Close Split"));
  connect(m_zoom, &QToolButton::clicked, this, &SplitHeader::zoomRequested);
  connect(m_close, &QToolButton::clicked, this, &SplitHeader::closeRequested);
  setZoomed(false);
}

QToolButton* SplitHeader::addButton(const QString& name) {
  auto* button = new QToolButton(this);
  button->setObjectName(name);
  button->setAutoRaise(true);
  // The keyboard stays with the terminal.
  button->setFocusPolicy(Qt::NoFocus);
  const int size = style()->pixelMetric(QStyle::PM_SmallIconSize);
  button->setIconSize(QSize(size, size));
  return button;
}

void SplitHeader::setTitle(const QString& title) {
  if (m_title != title) {
    m_title = title;
    setAccessibleName(title);
    updateToolTip();
    update();
  }
}

void SplitHeader::setStatus(qhostty::CommandStatus status,
                            const QString& text) {
  if (m_status != status || m_statusText != text) {
    m_status = status;
    m_statusText = text;
    setAccessibleDescription(text);
    updateToolTip();
    update();
  }
}

void SplitHeader::updateToolTip() {
  setToolTip(qhostty::plainToolTip(
      m_statusText.isEmpty() ? m_title : m_title + u'\n' + m_statusText));
}

void SplitHeader::setActive(bool active) {
  if (m_active != active) {
    m_active = active;
    update();
  }
}

void SplitHeader::setZoomed(bool zoomed) {
  m_zoom->setIcon(zoomed ? QIcon::fromTheme(QStringLiteral("window-restore"),
                                            style()->standardIcon(
                                                QStyle::SP_TitleBarNormalButton,
                                                nullptr, this))
                         : QIcon::fromTheme(QStringLiteral("window-maximize"),
                                            style()->standardIcon(
                                                QStyle::SP_TitleBarMaxButton,
                                                nullptr, this)));
  const QString label = zoomed ? tr("Show All Splits") : tr("Zoom Split");
  m_zoom->setToolTip(label);
  m_zoom->setAccessibleName(label);
}

void SplitHeader::contextMenuEvent(QContextMenuEvent* event) {
  emit menuRequested(event->globalPos());
}

void SplitHeader::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) {
    emit zoomRequested();
  }
}

void SplitHeader::mousePressEvent(QMouseEvent* event) {
  m_dragStart = event->position().toPoint();
  m_dragging = false;
  emit pressed();
}

void SplitHeader::mouseMoveEvent(QMouseEvent* event) {
  const QPoint moved = event->position().toPoint() - m_dragStart;
  if (!m_dragging && event->buttons().testFlag(Qt::LeftButton) &&
      moved.manhattanLength() >= QApplication::startDragDistance()) {
    m_dragging = true;
    emit dragStarted();
  }
}

void SplitHeader::paintEvent(QPaintEvent* /*event*/) {
  const int buttons = m_zoom->width() + m_close->width();
  QRect left = rect().adjusted(titleMargin, 0, -buttons - titleMargin, 0);
  QPainter painter(this);
  if (m_status != qhostty::CommandStatus::None) {
    QRect sign(QPoint(0, 0), QSize(qhostty::tabIconSize, qhostty::tabIconSize));
    sign.moveCenter(left.center());
    sign.moveLeft(left.left());
    qhostty::statusIcon(m_status).paint(
        &painter, QStyle::visualRect(layoutDirection(), rect(), sign));
    left.setLeft(sign.right() + titleMargin);
  }
  const QRect area = QStyle::visualRect(layoutDirection(), rect(), left);
  painter.setPen(palette().color(QPalette::WindowText));
  painter.drawText(
      area, Qt::AlignVCenter | Qt::AlignLeading | Qt::TextSingleLine,
      fontMetrics().elidedText(m_title, Qt::ElideMiddle, area.width()));
  if (!m_active) {
    constexpr qreal opacity = 0.2;
    QColor shadow = palette().color(QPalette::Shadow);
    shadow.setAlphaF(opacity * shadow.alphaF());
    painter.fillRect(rect(), shadow);
  }
}

SplitPane::SplitPane(TerminalWidget* terminal)
    : m_header(new SplitHeader(this)), m_terminal(terminal) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(m_header);
  layout->addWidget(terminal, 1);
  m_header->hide();
  // A change of the parent hides the terminal.
  terminal->show();

  const auto run = [this](const QString& action) {
    m_terminal->setFocus(Qt::MouseFocusReason);
    m_terminal->runBindingAction(action);
  };
  connect(m_header, &SplitHeader::pressed, terminal,
          [terminal] { terminal->setFocus(Qt::MouseFocusReason); });
  connect(m_header, &SplitHeader::menuRequested, terminal,
          &TerminalWidget::showContextMenu);
  // The drag can delete the header, so it starts after the mouse event.
  connect(m_header, &SplitHeader::dragStarted, terminal,
          &TerminalWidget::dragRequested, Qt::QueuedConnection);
  connect(m_header, &SplitHeader::zoomRequested, this,
          [run] { run(QStringLiteral("toggle_split_zoom")); });
  connect(m_header, &SplitHeader::closeRequested, this,
          [run] { run(QStringLiteral("close_surface")); });
  connect(terminal, &TerminalWidget::titleChanged, this,
          &SplitPane::updateTitle);
  updateTitle();
}

SplitPane* SplitPane::of(const TerminalWidget* terminal) {
  return terminal == nullptr
             ? nullptr
             : qobject_cast<SplitPane*>(terminal->parentWidget());
}

void SplitPane::setHeaderVisible(bool visible) {
  m_header->setVisible(visible);
  m_terminal->setHeaderVisible(visible);
}

void SplitPane::release() {
  TerminalWidget* terminal = std::exchange(m_terminal, nullptr);
  disconnect(terminal, nullptr, this, nullptr);
  disconnect(m_header, nullptr, nullptr, nullptr);
  terminal->setParent(nullptr);
  deleteLater();
}

void SplitPane::updateTitle() {
  const QString& title = m_terminal->title();
  const QString& directory = m_terminal->workingDirectory();
  m_header->setTitle(!title.isEmpty()       ? title
                     : !directory.isEmpty() ? directory
                                            : tr("Terminal"));
}
