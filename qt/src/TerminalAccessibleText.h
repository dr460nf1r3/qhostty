#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>

#include "CellGrid.h"

#include <optional>
#include <utility>

class QTimer;
class TerminalWidget;

// The shown text of a terminal for screen readers, and offsets into it.
class TerminalAccessibleText final : public QObject {
  Q_OBJECT

 public:
  // The terminal is also the parent.
  explicit TerminalAccessibleText(TerminalWidget* terminal);

  // Call when the terminal shows new content.
  void contentChanged();

  [[nodiscard]] QString text();
  [[nodiscard]] int cursor();
  [[nodiscard]] std::optional<std::pair<int, int>> selection();
  [[nodiscard]] QRect characterRect(int offset);
  [[nodiscard]] int offsetAt(const QPoint& position);

 private:
  void notify();
  void notifyTextChange(const QString& previous, const QString& current);
  [[nodiscard]] std::optional<qhostty::CellGrid> grid() const;
  [[nodiscard]] int offsetOfCell(int row, int column);
  [[nodiscard]] QPoint cellOfOffset(int offset);

  TerminalWidget* m_terminal;
  QTimer* m_timer;
  QString m_text;
  bool m_outdated = true;
  // The state that screen readers know.
  QString m_notifiedText;
  int m_notifiedCursor = -1;
};
