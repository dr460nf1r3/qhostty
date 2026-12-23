#pragma once

#include <QColor>
#include <QObject>
#include <QPoint>
#include <QStringList>

#include <ghostty_ext.h>

#include <cstdint>
#include <optional>

class QFrame;
class QLabel;
class QProgressBar;
class QScrollBar;
class QTimer;
class SearchBar;

// The widgets on top of a terminal, and their positions.
class TerminalOverlays final : public QObject {
  Q_OBJECT

 public:
  // The terminal is also the parent.
  explicit TerminalOverlays(QWidget* terminal);

  [[nodiscard]] SearchBar* searchBar() const { return m_searchBar; }

  // Call when the size of the terminal changes.
  void layout();

  void setBellVisible(bool visible);
  // An invalid color removes the dimming.
  void setDimming(const QColor& color);
  void showDropZone(const QRect& zone);
  void hideDropZone();
  void setDragHandleVisible(bool visible);
  void setReadOnly(bool readOnly);
  // Says where the input goes. An empty text removes the mark.
  void setInputMark(const QString& text);
  void setRendererFailed(bool failed);
  void setExitCode(uint32_t code);
  void setKeyState(const QStringList& tables, const QStringList& sequence);
  void showGridSize(const ghostty_surface_size_s& size,
                    ghostty_config_t config);
  void setProgress(const ghostty_action_progress_report_s& progress);
  void clearProgress();
  void setScrollbar(const ghostty_action_scrollbar_s& scrollbar);
  void hideScrollbar();

 signals:
  // The user moved the drag handle.
  void dragStarted();
  void scrollRequested(quint64 row);
  // In percent, or nothing if there is no value to show.
  void progressChanged(std::optional<int> percent);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void updateColors();
  void updateStatus();

  QWidget* m_terminal;
  QWidget* m_dimming;
  SearchBar* m_searchBar;
  QFrame* m_bellBorder;
  QLabel* m_gridSize;
  QTimer* m_gridSizeTimer;
  QWidget* m_dropZone;
  QLabel* m_dragHandle;
  QPoint m_dragStart;
  QLabel* m_status;
  QLabel* m_readOnlyBadge;
  QLabel* m_inputBadge;
  QLabel* m_keyStateBadge;
  QProgressBar* m_progressBar;
  QTimer* m_progressTimer;
  QScrollBar* m_scrollBar;
  bool m_rendererFailed = false;
  std::optional<uint32_t> m_exitCode = std::nullopt;
  uint64_t m_lastRow = 0;
};
