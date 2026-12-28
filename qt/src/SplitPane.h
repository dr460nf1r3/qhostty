#pragma once

#include "TabColors.h"

#include <QPoint>
#include <QString>
#include <QWidget>

class QToolButton;
class TerminalWidget;

// The bar above a split, with its title and buttons.
class SplitHeader final : public QWidget {
  Q_OBJECT

 public:
  explicit SplitHeader(QWidget* parent = nullptr);

  void setTitle(const QString& title);
  // A sign before the title, and its explanation.
  void setStatus(qhostty::CommandStatus status, const QString& text);
  // The headers of the other splits are darker, as in Konsole.
  void setActive(bool active);
  void setZoomed(bool zoomed);

 signals:
  void pressed();
  void dragStarted();
  void menuRequested(const QPoint& globalPosition);
  void zoomRequested();
  void closeRequested();

 protected:
  void contextMenuEvent(QContextMenuEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  QToolButton* addButton(const QString& name);
  void updateToolTip();

  QToolButton* m_zoom;
  QToolButton* m_close;
  QString m_title;
  qhostty::CommandStatus m_status = qhostty::CommandStatus::None;
  QString m_statusText;
  QPoint m_dragStart;
  bool m_dragging = false;
  bool m_active = false;
};

// A terminal in the layout of a tab, with an optional header.
class SplitPane final : public QWidget {
  Q_OBJECT

 public:
  // Becomes the parent of the terminal.
  explicit SplitPane(TerminalWidget* terminal);

  // Null if the terminal is in no tab.
  [[nodiscard]] static SplitPane* of(const TerminalWidget* terminal);

  [[nodiscard]] TerminalWidget* terminal() const { return m_terminal; }
  [[nodiscard]] SplitHeader* header() const { return m_header; }
  void setHeaderVisible(bool visible);
  // Removes the terminal and deletes this pane later. The pane stays in its
  // tree until the caller takes it.
  void release();

 private:
  void updateTitle();

  SplitHeader* m_header;
  TerminalWidget* m_terminal;
};
