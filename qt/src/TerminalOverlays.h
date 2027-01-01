#pragma once

#include <QColor>
#include <QObject>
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
class SplitHandle;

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
  // Names the container. An empty text removes the mark.
  void setContainerMark(const QString& text);
  void setRendererFailed(bool failed);
  // No code removes the message.
  void setExitCode(std::optional<uint32_t> code);
  void setKeyState(const QStringList& tables, const QStringList& sequence);
  void showGridSize(const ghostty_surface_size_s& size,
                    ghostty_config_t config);
  void setProgress(const ghostty_action_progress_report_s& progress);
  void clearProgress();
  // The progress in the status of a program, with OSC 7501. It stays until the
  // status changes. The progress from setProgress() has priority.
  void setProgramProgress(
      std::optional<ghostty_action_progress_report_s> progress);
  void setScrollbar(const ghostty_action_scrollbar_s& scrollbar);
  // The scrollbar has its own space, which is the right contents margin of the
  // terminal. The space stays empty without a scrollback, so that full-screen
  // programs do not change the size of the terminal.
  void setScrollbarEnabled(bool enabled);

 signals:
  // The buttons of the message that the shell ended.
  void restartRequested();
  void closeRequested();
  // The user moved the drag handle.
  void dragStarted();
  void scrollRequested(quint64 row);
  // In percent, or nothing if there is no value to show.
  void progressChanged(std::optional<int> percent);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void createStatus();
  // An empty text hides the badge.
  void setBadgeText(QLabel* badge, const QString& text);
  void updateColors();
  void updateStatus();
  void showProgress(const ghostty_action_progress_report_s& progress);

  QWidget* m_terminal;
  QWidget* m_dimming;
  SearchBar* m_searchBar;
  QFrame* m_bellBorder;
  QLabel* m_gridSize;
  QTimer* m_gridSizeTimer;
  QWidget* m_dropZone;
  SplitHandle* m_dragHandle;
  QFrame* m_statusFrame;
  QLabel* m_status;
  QWidget* m_exitButtons;
  QLabel* m_readOnlyBadge;
  QLabel* m_inputBadge;
  QLabel* m_containerBadge;
  QLabel* m_keyStateBadge;
  QProgressBar* m_progressBar;
  // Runs while the bar shows the progress from setProgress().
  QTimer* m_progressTimer;
  std::optional<ghostty_action_progress_report_s> m_programProgress =
      std::nullopt;
  QScrollBar* m_scrollBar;
  bool m_rendererFailed = false;
  std::optional<uint32_t> m_exitCode = std::nullopt;
  bool m_scrollbarEnabled = false;
  uint64_t m_lastRow = 0;
};
