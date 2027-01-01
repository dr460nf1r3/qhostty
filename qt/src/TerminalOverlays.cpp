#include "TerminalOverlays.h"

#include "ConfigReader.h"
#include "OverlayStyle.h"
#include "SearchBar.h"
#include "SplitHandle.h"
#include "TabColors.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace {
using namespace std::chrono_literals;

constexpr int margin = 8;
constexpr int progressHeight = 4;
constexpr int statusWidth = 420;
// Programs can end without removing their progress.
constexpr auto progressTimeout = 15s;
constexpr std::chrono::nanoseconds defaultGridSizeDuration = 750ms;

QLabel* createBadge(const QString& name, QWidget* parent) {
  auto* badge = new QLabel(parent);
  badge->setObjectName(name);
  badge->setFrameShape(QFrame::StyledPanel);
  badge->setContentsMargins(6, 3, 6, 3);
  badge->setAutoFillBackground(true);
  badge->hide();
  return badge;
}

QString cssColor(const QColor& color, double opacity) {
  return QStringLiteral("rgba(%1, %2, %3, %4)")
      .arg(color.red())
      .arg(color.green())
      .arg(color.blue())
      .arg(opacity);
}
}  // namespace

TerminalOverlays::TerminalOverlays(QWidget* terminal)
    : QObject(terminal),
      m_terminal(terminal),
      // First, so that it does not dim the other widgets.
      m_dimming(new QWidget(terminal)),
      m_searchBar(new SearchBar(terminal)),
      m_bellBorder(new QFrame(terminal)),
      m_gridSize(new QLabel(terminal)),
      m_gridSizeTimer(new QTimer(this)),
      m_dropZone(new QWidget(terminal)),
      m_dragHandle(new SplitHandle(terminal)),
      m_statusFrame(new QFrame(terminal)),
      m_status(new QLabel(m_statusFrame)),
      m_exitButtons(new QWidget(m_statusFrame)),
      m_readOnlyBadge(
          createBadge(QStringLiteral("qhostty-readonly"), terminal)),
      m_inputBadge(createBadge(QStringLiteral("qhostty-input"), terminal)),
      m_containerBadge(
          createBadge(QStringLiteral("qhostty-container"), terminal)),
      m_keyStateBadge(
          createBadge(QStringLiteral("qhostty-key-state"), terminal)),
      m_progressBar(new QProgressBar(terminal)),
      m_progressTimer(new QTimer(this)),
      m_scrollBar(new QScrollBar(Qt::Vertical, terminal)) {
  m_dimming->setObjectName(QStringLiteral("qhostty-unfocused-split"));
  m_dimming->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  m_dimming->setAttribute(Qt::WA_StyledBackground, true);
  m_dimming->hide();

  m_searchBar->hide();
  m_searchBar->installEventFilter(this);

  m_bellBorder->setObjectName(QStringLiteral("qhostty-bell-border"));
  m_bellBorder->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  m_bellBorder->hide();

  m_gridSize->setObjectName(QStringLiteral("qhostty-resize-overlay"));
  m_gridSize->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  m_gridSize->hide();
  m_gridSizeTimer->setSingleShot(true);
  connect(m_gridSizeTimer, &QTimer::timeout, m_gridSize, &QWidget::hide);

  m_dropZone->setObjectName(QStringLiteral("qhostty-drop-zone"));
  m_dropZone->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  m_dropZone->setAttribute(Qt::WA_StyledBackground, true);
  m_dropZone->hide();

  connect(m_dragHandle, &SplitHandle::dragStarted, this,
          &TerminalOverlays::dragStarted);
  m_dragHandle->hide();

  createStatus();

  m_readOnlyBadge->setText(tr("Read-only"));
  m_inputBadge->setBackgroundRole(QPalette::Highlight);
  m_inputBadge->setForegroundRole(QPalette::HighlightedText);

  m_progressBar->setObjectName(QStringLiteral("qhostty-progress"));
  m_progressBar->setTextVisible(false);
  m_progressBar->setFixedHeight(progressHeight);
  m_progressBar->hide();
  m_progressTimer->setSingleShot(true);
  m_progressTimer->setInterval(progressTimeout);
  connect(m_progressTimer, &QTimer::timeout, this,
          &TerminalOverlays::clearProgress);

  m_scrollBar->setObjectName(QStringLiteral("qhostty-scrollbar"));
  m_scrollBar->hide();
  connect(m_scrollBar, &QScrollBar::valueChanged, this, [this](int value) {
    if (m_lastRow == 0 || m_scrollBar->maximum() == 0) {
      return;
    }
    emit scrollRequested(static_cast<quint64>(
        std::llround(static_cast<double>(value) / m_scrollBar->maximum() *
                     static_cast<double>(m_lastRow))));
  });

  updateColors();
  m_terminal->installEventFilter(this);
}

void TerminalOverlays::createStatus() {
  m_statusFrame->setObjectName(QStringLiteral("qhostty-status-frame"));
  m_statusFrame->setCursor(Qt::ArrowCursor);
  m_status->setObjectName(QStringLiteral("qhostty-status"));
  m_status->setAlignment(Qt::AlignCenter);
  m_status->setWordWrap(true);

  const auto createButton = [this](const QString& icon, const QString& text) {
    auto* button = new QPushButton(QIcon::fromTheme(icon), text, m_exitButtons);
    // The keyboard stays with the terminal, where any key closes it.
    button->setFocusPolicy(Qt::NoFocus);
    return button;
  };
  auto* restart = createButton(QStringLiteral("view-refresh"), tr("Restart"));
  restart->setObjectName(QStringLiteral("qhostty-restart"));
  auto* close = createButton(QStringLiteral("window-close"), tr("Close"));
  // Queued, because these can delete the terminal.
  connect(restart, &QPushButton::clicked, this,
          &TerminalOverlays::restartRequested, Qt::QueuedConnection);
  connect(close, &QPushButton::clicked, this, &TerminalOverlays::closeRequested,
          Qt::QueuedConnection);
  auto* buttons = new QHBoxLayout(m_exitButtons);
  buttons->setContentsMargins(0, 0, 0, 0);
  buttons->addStretch();
  buttons->addWidget(restart);
  buttons->addWidget(close);
  buttons->addStretch();

  auto* layout = new QVBoxLayout(m_statusFrame);
  layout->addWidget(m_status);
  layout->addWidget(m_exitButtons);
  m_statusFrame->hide();
}

void TerminalOverlays::layout() {
  const QRect area = m_terminal->rect();
  m_dimming->setGeometry(area);
  m_bellBorder->setGeometry(area);

  const int scrollWidth =
      m_scrollbarEnabled ? m_scrollBar->sizeHint().width() : 0;
  m_terminal->setContentsMargins(0, 0, scrollWidth, 0);
  const int width = (std::max)(0, area.width() - scrollWidth);
  m_scrollBar->setGeometry(width, 0, scrollWidth, area.height());
  m_scrollBar->raise();
  m_progressBar->setGeometry(0, 0, width, progressHeight);

  const QSize searchSize = m_searchBar->sizeHint().boundedTo(
      {(std::max)(0, width - 2 * margin),
       (std::max)(0, area.height() - 2 * margin)});
  m_searchBar->setGeometry(
      {{(std::max)(margin, width - searchSize.width() - margin), margin},
       searchSize});

  // At the right, because the prompt is at the left.
  int badgeTop = margin;
  if (!m_searchBar->isHidden()) {
    badgeTop += searchSize.height() + margin;
  }
  for (QLabel* badge : {m_readOnlyBadge, m_inputBadge, m_containerBadge}) {
    const QSize size = badge->sizeHint();
    badge->setGeometry(
        {{(std::max)(margin, width - size.width() - margin), badgeTop}, size});
    badge->raise();
    if (!badge->isHidden()) {
      badgeTop += size.height() + margin;
    }
  }
  const QSize keySize = m_keyStateBadge->sizeHint();
  m_keyStateBadge->setGeometry(
      {{(std::max)(margin, width - keySize.width() - margin),
        (std::max)(0, area.height() - keySize.height() - margin)},
       keySize});
  m_keyStateBadge->raise();

  const int textWidth = std::clamp(width - 4 * margin, 0, statusWidth);
  const int textHeight =
      (std::min)(m_statusFrame->sizeHint().height(), area.height());
  m_statusFrame->setGeometry((width - textWidth) / 2,
                             (area.height() - textHeight) / 2, textWidth,
                             textHeight);
  m_statusFrame->raise();

  m_dragHandle->adjustSize();
  m_dragHandle->move((area.width() - m_dragHandle->width()) / 2, 0);
  m_dragHandle->raise();
}

void TerminalOverlays::setBellVisible(bool visible) {
  m_bellBorder->setVisible(visible);
  if (visible) {
    m_bellBorder->raise();
  }
}

void TerminalOverlays::setDimming(const QColor& color) {
  m_dimming->setVisible(color.isValid());
  if (color.isValid()) {
    m_dimming->setStyleSheet(
        QStringLiteral("#qhostty-unfocused-split { background: %1; }")
            .arg(cssColor(color, color.alphaF())));
  }
}

void TerminalOverlays::showDropZone(const QRect& zone) {
  m_dropZone->setGeometry(zone);
  m_dropZone->show();
  m_dropZone->raise();
}

void TerminalOverlays::hideDropZone() {
  m_dropZone->hide();
}

void TerminalOverlays::setDragHandleVisible(bool visible) {
  m_dragHandle->setVisible(visible);
  layout();
}

void TerminalOverlays::setReadOnly(bool readOnly) {
  m_readOnlyBadge->setVisible(readOnly);
  layout();
}

void TerminalOverlays::setInputMark(const QString& text) {
  setBadgeText(m_inputBadge, text);
}

void TerminalOverlays::setContainerMark(const QString& text) {
  if (m_containerBadge->text() != text) {
    setBadgeText(m_containerBadge, text);
  }
}

void TerminalOverlays::setBadgeText(QLabel* badge, const QString& text) {
  badge->setText(text);
  badge->setVisible(!text.isEmpty());
  layout();
}

void TerminalOverlays::setRendererFailed(bool failed) {
  m_rendererFailed = failed;
  updateStatus();
}

void TerminalOverlays::setExitCode(std::optional<uint32_t> code) {
  m_exitCode = code;
  updateStatus();
}

void TerminalOverlays::updateStatus() {
  if (m_rendererFailed) {
    m_status->setText(tr("The terminal renderer stopped unexpectedly."));
  } else if (m_exitCode) {
    m_status->setText(tr("The shell exited with status %1.").arg(*m_exitCode));
  }
  m_exitButtons->setVisible(m_exitCode.has_value());
  m_statusFrame->setVisible(m_rendererFailed || m_exitCode);
  layout();
}

void TerminalOverlays::setKeyState(const QStringList& tables,
                                   const QStringList& sequence) {
  QStringList state;
  if (!tables.isEmpty()) {
    state.append(tr("Table: %1").arg(tables.join(QStringLiteral(", "))));
  }
  if (!sequence.isEmpty()) {
    state.append(tr("Sequence: %1").arg(sequence.join(u' ')));
  }
  setBadgeText(m_keyStateBadge, state.join(QStringLiteral("  ")));
}

void TerminalOverlays::showGridSize(const ghostty_surface_size_s& size,
                                    ghostty_config_t config) {
  qhostty::applyOverlayStyle(m_gridSize, m_terminal->palette());
  m_gridSize->setText(
      QStringLiteral("%1 x %2").arg(size.columns).arg(size.rows));
  m_gridSize->adjustSize();

  const QByteArrayView where =
      qhostty::configText(config, "resize-overlay-position");
  const int width = m_terminal->contentsRect().width();
  const int left = margin;
  const int right = width - m_gridSize->width() - margin;
  const int centerX = (width - m_gridSize->width()) / 2;
  const int top = margin;
  const int bottom = m_terminal->height() - m_gridSize->height() - margin;
  const int centerY = (m_terminal->height() - m_gridSize->height()) / 2;
  int x = centerX;
  int y = centerY;
  if (where.startsWith("top")) {
    y = top;
  } else if (where.startsWith("bottom")) {
    y = bottom;
  }
  if (where.endsWith("left")) {
    x = left;
  } else if (where.endsWith("right")) {
    x = right;
  }
  m_gridSize->move(x, y);
  m_gridSize->show();
  m_gridSize->raise();

  const std::chrono::nanoseconds duration(
      qhostty::configValue<uint64_t>(config, "resize-overlay-duration")
          .value_or(defaultGridSizeDuration.count()));
  constexpr std::chrono::milliseconds longest(
      (std::numeric_limits<int>::max)());
  m_gridSizeTimer->start((std::min)(
      std::chrono::duration_cast<std::chrono::milliseconds>(duration),
      longest));
}

void TerminalOverlays::setProgress(
    const ghostty_action_progress_report_s& progress) {
  if (progress.state == GHOSTTY_PROGRESS_STATE_REMOVE) {
    clearProgress();
    return;
  }
  m_progressTimer->start();
  showProgress(progress);
}

void TerminalOverlays::setProgramProgress(
    std::optional<ghostty_action_progress_report_s> progress) {
  m_programProgress = progress;
  if (!m_progressTimer->isActive()) {
    clearProgress();
  }
}

void TerminalOverlays::showProgress(
    const ghostty_action_progress_report_s& progress) {
  QPalette palette = m_terminal->palette();
  if (progress.state == GHOSTTY_PROGRESS_STATE_ERROR) {
    palette.setColor(QPalette::Highlight, qhostty::errorColor());
  } else if (progress.state == GHOSTTY_PROGRESS_STATE_PAUSE) {
    palette.setColor(QPalette::Highlight, qhostty::warningColor());
  }
  m_progressBar->setPalette(palette);

  const bool hasValue = progress.progress >= 0;
  if (progress.state == GHOSTTY_PROGRESS_STATE_INDETERMINATE ||
      (!hasValue && progress.state != GHOSTTY_PROGRESS_STATE_PAUSE)) {
    m_progressBar->setRange(0, 0);
    emit progressChanged(std::nullopt);
  } else {
    constexpr int complete = 100;
    m_progressBar->setRange(0, complete);
    m_progressBar->setValue(
        hasValue ? std::clamp<int>(progress.progress, 0, complete) : complete);
    emit progressChanged(m_progressBar->value());
  }
  m_progressBar->show();
  m_progressBar->raise();
  layout();
}

void TerminalOverlays::clearProgress() {
  m_progressTimer->stop();
  if (m_programProgress) {
    showProgress(*m_programProgress);
    return;
  }
  m_progressBar->hide();
  emit progressChanged(std::nullopt);
}

void TerminalOverlays::setScrollbar(
    const ghostty_action_scrollbar_s& scrollbar) {
  m_lastRow =
      scrollbar.total > scrollbar.len ? scrollbar.total - scrollbar.len : 0;
  const uint64_t displayMaximum =
      std::min<uint64_t>(m_lastRow, (std::numeric_limits<int>::max)());
  const int displayValue =
      m_lastRow == 0 ? 0
                     : static_cast<int>(
                           std::llround(static_cast<double>(scrollbar.offset) /
                                        static_cast<double>(m_lastRow) *
                                        static_cast<double>(displayMaximum)));
  const int pageStep =
      scrollbar.total == 0
          ? 1
          : (std::max)(1, static_cast<int>(std::llround(
                              static_cast<double>(scrollbar.len) /
                              static_cast<double>(scrollbar.total) *
                              static_cast<double>(displayMaximum))));

  const QSignalBlocker blocker(m_scrollBar);
  m_scrollBar->setRange(0, static_cast<int>(displayMaximum));
  m_scrollBar->setPageStep(pageStep);
  m_scrollBar->setValue(displayValue);
  m_scrollBar->setVisible(m_scrollbarEnabled && m_lastRow > 0);
}

void TerminalOverlays::setScrollbarEnabled(bool enabled) {
  m_scrollbarEnabled = enabled;
  m_scrollBar->setVisible(m_scrollbarEnabled && m_lastRow > 0);
  layout();
}

bool TerminalOverlays::eventFilter(QObject* watched, QEvent* event) {
  if (watched == m_terminal && event->type() == QEvent::PaletteChange) {
    updateColors();
  } else if (watched == m_terminal && event->type() == QEvent::StyleChange) {
    // The width of the scrollbar depends on the style.
    layout();
  } else if (watched == m_searchBar && event->type() == QEvent::LayoutRequest) {
    // The match count changes the width.
    layout();
  }
  return QObject::eventFilter(watched, event);
}

void TerminalOverlays::updateColors() {
  qhostty::applyOverlayStyle(m_statusFrame, m_terminal->palette());
  constexpr double dropZoneOpacity = 0.35;
  const QColor highlight = m_terminal->palette().color(QPalette::Highlight);
  m_bellBorder->setStyleSheet(
      QStringLiteral("#qhostty-bell-border { border: 2px solid %1; }")
          .arg(highlight.name()));
  m_dropZone->setStyleSheet(
      QStringLiteral(
          "#qhostty-drop-zone { background: %1; border: 2px solid %2; }")
          .arg(cssColor(highlight, dropZoneOpacity), highlight.name()));
}
