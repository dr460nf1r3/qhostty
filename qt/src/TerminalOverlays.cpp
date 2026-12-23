#include "TerminalOverlays.h"

#include "ConfigReader.h"
#include "SearchBar.h"

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QPalette>
#include <QProgressBar>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>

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
      m_dragHandle(new QLabel(QStringLiteral("\u2022\u2022\u2022"), terminal)),
      m_status(new QLabel(terminal)),
      m_readOnlyBadge(
          createBadge(QStringLiteral("qhostty-readonly"), terminal)),
      m_inputBadge(createBadge(QStringLiteral("qhostty-input"), terminal)),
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
  m_gridSize->setStyleSheet(QStringLiteral(
      "#qhostty-resize-overlay { background: rgba(32, 32, 32, 220); "
      "color: white; border-radius: 6px; padding: 4px 10px; }"));
  m_gridSize->hide();
  m_gridSizeTimer->setSingleShot(true);
  connect(m_gridSizeTimer, &QTimer::timeout, m_gridSize, &QWidget::hide);

  m_dropZone->setObjectName(QStringLiteral("qhostty-drop-zone"));
  m_dropZone->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  m_dropZone->setAttribute(Qt::WA_StyledBackground, true);
  m_dropZone->hide();

  m_dragHandle->setObjectName(QStringLiteral("qhostty-drag-handle"));
  m_dragHandle->setAlignment(Qt::AlignCenter);
  m_dragHandle->setCursor(Qt::OpenHandCursor);
  m_dragHandle->setToolTip(tr("Drag to move this split"));
  m_dragHandle->setStyleSheet(QStringLiteral(
      "#qhostty-drag-handle { background: rgba(32, 32, 32, 160); "
      "color: rgba(255, 255, 255, 200); border-bottom-left-radius: 6px; "
      "border-bottom-right-radius: 6px; padding: 0px 8px; }"));
  m_dragHandle->installEventFilter(this);
  m_dragHandle->hide();

  m_status->setObjectName(QStringLiteral("qhostty-status"));
  m_status->setFrameShape(QFrame::StyledPanel);
  m_status->setAlignment(Qt::AlignCenter);
  m_status->setWordWrap(true);
  m_status->hide();

  m_readOnlyBadge->setText(tr("Read-only"));
  m_inputBadge->setBackgroundRole(QPalette::Highlight);
  m_inputBadge->setForegroundRole(QPalette::HighlightedText);
  m_inputBadge->setAutoFillBackground(true);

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

void TerminalOverlays::layout() {
  const QRect area = m_terminal->rect();
  m_dimming->setGeometry(area);
  m_bellBorder->setGeometry(area);

  const int scrollWidth =
      m_scrollBar->isHidden() ? 0 : m_scrollBar->sizeHint().width();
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

  const auto bottom = [&area](const QSize& size) {
    return (std::max)(0, area.height() - size.height() - margin);
  };
  const QSize readOnlySize = m_readOnlyBadge->sizeHint();
  m_readOnlyBadge->setGeometry({{margin, bottom(readOnlySize)}, readOnlySize});
  m_readOnlyBadge->raise();
  m_inputBadge->setGeometry({{margin, margin}, m_inputBadge->sizeHint()});
  m_inputBadge->raise();
  const QSize keySize = m_keyStateBadge->sizeHint();
  m_keyStateBadge->setGeometry(
      {{(std::max)(margin, width - keySize.width() - margin), bottom(keySize)},
       keySize});
  m_keyStateBadge->raise();

  const int textWidth = std::clamp(width - 4 * margin, 0, statusWidth);
  const int textHeight =
      (std::min)(m_status->sizeHint().height(), area.height());
  m_status->setGeometry((width - textWidth) / 2,
                        (area.height() - textHeight) / 2, textWidth,
                        textHeight);
  m_status->raise();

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
  m_inputBadge->setText(text);
  m_inputBadge->setVisible(!text.isEmpty());
  layout();
}

void TerminalOverlays::setRendererFailed(bool failed) {
  m_rendererFailed = failed;
  updateStatus();
}

void TerminalOverlays::setExitCode(uint32_t code) {
  m_exitCode = code;
  updateStatus();
}

void TerminalOverlays::updateStatus() {
  if (m_rendererFailed) {
    m_status->setText(tr("The terminal renderer stopped unexpectedly."));
  } else if (m_exitCode) {
    m_status->setText(tr("The shell exited with status %1.").arg(*m_exitCode));
  }
  m_status->setVisible(m_rendererFailed || m_exitCode);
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
  m_keyStateBadge->setText(state.join(QStringLiteral("  ")));
  m_keyStateBadge->setVisible(!state.isEmpty());
  layout();
}

void TerminalOverlays::showGridSize(const ghostty_surface_size_s& size,
                                    ghostty_config_t config) {
  m_gridSize->setText(
      QStringLiteral("%1 x %2").arg(size.columns).arg(size.rows));
  m_gridSize->adjustSize();

  const QByteArrayView where =
      qhostty::configText(config, "resize-overlay-position");
  const int left = margin;
  const int right = m_terminal->width() - m_gridSize->width() - margin;
  const int centerX = (m_terminal->width() - m_gridSize->width()) / 2;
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

  QPalette palette = m_terminal->palette();
  if (progress.state == GHOSTTY_PROGRESS_STATE_ERROR) {
    palette.setColor(QPalette::Highlight, QColor(210, 55, 55));
  } else if (progress.state == GHOSTTY_PROGRESS_STATE_PAUSE) {
    palette.setColor(QPalette::Highlight, QColor(220, 145, 35));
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
  m_progressTimer->start();
  layout();
}

void TerminalOverlays::clearProgress() {
  m_progressTimer->stop();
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
  // The layout changes only when the scrollbar appears or disappears.
  if (const bool visible = m_lastRow > 0; visible == m_scrollBar->isHidden()) {
    m_scrollBar->setVisible(visible);
    layout();
  }
}

void TerminalOverlays::hideScrollbar() {
  m_lastRow = 0;
  m_scrollBar->hide();
  layout();
}

bool TerminalOverlays::eventFilter(QObject* watched, QEvent* event) {
  if (watched == m_terminal && event->type() == QEvent::PaletteChange) {
    updateColors();
  } else if (watched == m_searchBar && event->type() == QEvent::LayoutRequest) {
    // The match count changes the width.
    layout();
  } else if (watched == m_dragHandle) {
    if (event->type() == QEvent::MouseButtonPress) {
      const auto* press = static_cast<QMouseEvent*>(event);
      m_dragStart = press->position().toPoint();
      return press->button() == Qt::LeftButton;
    }
    if (event->type() == QEvent::MouseMove) {
      const auto* move = static_cast<QMouseEvent*>(event);
      const QPoint distance = move->position().toPoint() - m_dragStart;
      if (move->buttons().testFlag(Qt::LeftButton) &&
          distance.manhattanLength() >= QApplication::startDragDistance()) {
        emit dragStarted();
        return true;
      }
    }
  }
  return QObject::eventFilter(watched, event);
}

void TerminalOverlays::updateColors() {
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
