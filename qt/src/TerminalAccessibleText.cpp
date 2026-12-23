#include "TerminalAccessibleText.h"

#include "TerminalText.h"
#include "TerminalWidget.h"

#include <QAccessible>
#include <QTimer>

#include <algorithm>
#include <chrono>

namespace {
using namespace std::chrono_literals;

// Screen readers get changes at most this often.
constexpr auto notifyInterval = 200ms;
}  // namespace

TerminalAccessibleText::TerminalAccessibleText(TerminalWidget* terminal)
    : QObject(terminal), m_terminal(terminal), m_timer(new QTimer(this)) {
  m_timer->setSingleShot(true);
  m_timer->setInterval(notifyInterval);
  connect(m_timer, &QTimer::timeout, this, &TerminalAccessibleText::notify);
}

void TerminalAccessibleText::contentChanged() {
  m_outdated = true;
  if (QAccessible::isActive() && m_terminal->hasFocus() &&
      !m_timer->isActive()) {
    m_timer->start();
  }
}

QString TerminalAccessibleText::text() {
  if (m_outdated) {
    m_outdated = false;
    m_text = qhostty::viewportText(m_terminal->surface());
  }
  return m_text;
}

std::optional<qhostty::CellGrid> TerminalAccessibleText::grid() const {
  return qhostty::CellGrid::of(m_terminal->surface(),
                               m_terminal->devicePixelRatioF());
}

// The viewport text has one line per logical line. A soft-wrapped line
// covers more than one row.
int TerminalAccessibleText::offsetOfCell(int row, int column) {
  const std::optional<qhostty::CellGrid> cells = grid();
  const QString all = text();
  if (!cells) {
    return 0;
  }
  int offset = 0;
  int firstRow = 0;
  for (const QStringView line : QStringView(all).split(u'\n')) {
    const int rows = (std::max)(
        1,
        static_cast<int>((line.size() + cells->columns - 1) / cells->columns));
    if (row < firstRow + rows) {
      const int inLine = (row - firstRow) * cells->columns + column;
      return offset + std::clamp(inLine, 0, static_cast<int>(line.size()));
    }
    offset += static_cast<int>(line.size()) + 1;
    firstRow += rows;
  }
  return static_cast<int>(all.size());
}

QPoint TerminalAccessibleText::cellOfOffset(int offset) {
  const std::optional<qhostty::CellGrid> cells = grid();
  if (!cells) {
    return {};
  }
  int lineStart = 0;
  int firstRow = 0;
  const QString all = text();
  for (const QStringView line : QStringView(all).split(u'\n')) {
    if (offset <= lineStart + line.size()) {
      const int inLine = offset - lineStart;
      return {inLine % cells->columns, firstRow + inLine / cells->columns};
    }
    firstRow += (std::max)(
        1,
        static_cast<int>((line.size() + cells->columns - 1) / cells->columns));
    lineStart += static_cast<int>(line.size()) + 1;
  }
  return {0, firstRow};
}

int TerminalAccessibleText::cursor() {
  const std::optional<qhostty::CellGrid> cells = grid();
  if (!cells) {
    return 0;
  }
  const int column =
      static_cast<int>((cells->cursor.x() - cells->left) / cells->cellWidth);
  const int row =
      static_cast<int>((cells->cursor.y() - cells->top) / cells->cellHeight) -
      1;
  return offsetOfCell(row, column);
}

std::optional<std::pair<int, int>> TerminalAccessibleText::selection() {
  const ghostty_surface_t surface = m_terminal->surface();
  if (surface == nullptr || !ghostty_surface_has_selection(surface)) {
    return std::nullopt;
  }
  ghostty_text_s text = {};
  if (!ghostty_surface_read_selection(surface, &text)) {
    return std::nullopt;
  }
  const uint32_t start = text.offset_start;
  const uint32_t length = text.offset_len;
  // Ghostty sets a negative position if the selection is not on the screen.
  const bool visible = text.tl_px_x >= 0;
  ghostty_surface_free_text(surface, &text);
  if (!visible) {
    return std::nullopt;
  }

  // The offsets count cells: row * columns + column.
  const std::optional<qhostty::CellGrid> cells = grid();
  if (!cells) {
    return std::nullopt;
  }
  const auto columns = static_cast<uint32_t>(cells->columns);
  const uint32_t end = start + length;
  return std::pair{offsetOfCell(static_cast<int>(start / columns),
                                static_cast<int>(start % columns)),
                   offsetOfCell(static_cast<int>(end / columns),
                                static_cast<int>(end % columns) + 1)};
}

QRect TerminalAccessibleText::characterRect(int offset) {
  const std::optional<qhostty::CellGrid> cells = grid();
  if (!cells) {
    return {};
  }
  const QPoint cell = cellOfOffset(offset);
  return QRectF(cells->left + cell.x() * cells->cellWidth,
                cells->top + cell.y() * cells->cellHeight, cells->cellWidth,
                cells->cellHeight)
      .toAlignedRect();
}

int TerminalAccessibleText::offsetAt(const QPoint& position) {
  const std::optional<qhostty::CellGrid> cells = grid();
  if (!cells) {
    return -1;
  }
  const int column =
      static_cast<int>((position.x() - cells->left) / cells->cellWidth);
  const int row =
      static_cast<int>((position.y() - cells->top) / cells->cellHeight);
  return offsetOfCell((std::max)(0, row), (std::max)(0, column));
}

void TerminalAccessibleText::notify() {
  const QString previous = std::exchange(m_notifiedText, text());
  if (previous != m_notifiedText && !previous.isEmpty()) {
    notifyTextChange(previous, m_notifiedText);
  }
  const int position = cursor();
  if (position != std::exchange(m_notifiedCursor, position)) {
    QAccessibleTextCursorEvent event(m_terminal, position);
    QAccessible::updateAccessibility(&event);
  }
}

// Sends only the changed middle part of the text, so that screen readers do
// not read the whole screen again.
void TerminalAccessibleText::notifyTextChange(const QString& previous,
                                              const QString& current) {
  qsizetype prefix = 0;
  while (prefix < previous.size() && prefix < current.size() &&
         previous[prefix] == current[prefix]) {
    ++prefix;
  }
  if (prefix > 0 && prefix < current.size() &&
      current[prefix].isLowSurrogate()) {
    --prefix;
  }
  qsizetype suffix = 0;
  while (suffix < previous.size() - prefix &&
         suffix < current.size() - prefix &&
         previous[previous.size() - suffix - 1] ==
             current[current.size() - suffix - 1]) {
    ++suffix;
  }
  if (suffix > 0 && current.size() - suffix > prefix &&
      current[current.size() - suffix].isLowSurrogate()) {
    --suffix;
  }
  QAccessibleTextUpdateEvent event(
      m_terminal, static_cast<int>(prefix),
      previous.sliced(prefix, previous.size() - prefix - suffix),
      current.sliced(prefix, current.size() - prefix - suffix));
  event.setCursorPosition(cursor());
  QAccessible::updateAccessibility(&event);
}
