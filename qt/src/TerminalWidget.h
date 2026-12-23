#pragma once

#include "FramePresenter.h"
#include "Notifications.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QSurfaceFormat>
#include <QPoint>
#include <QRect>
#include <QPointer>
#include <QStringList>

#include <ghostty_ext.h>

#include <optional>
#include <utility>

class QAction;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFocusEvent;
class QFrame;
class QHideEvent;
class QInputMethodEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QMimeData;
class QMouseEvent;
class QProgressBar;
class QResizeEvent;
class QScrollBar;
class QShowEvent;
class QTimer;
class QWheelEvent;
class GhosttyApp;
class InspectorWindow;
class OutputMonitor;

class TerminalWidget final : public QOpenGLWidget {
  Q_OBJECT

 public:
  explicit TerminalWidget(GhosttyApp* app,
                          QWidget* parent = nullptr,
                          const ghostty_surface_config_s* baseConfig = nullptr);
  ~TerminalWidget() override;

  [[nodiscard]] ghostty_surface_t surface() const { return m_surface; }
  [[nodiscard]] ghostty_config_t config() const { return m_appliedConfig; }
  [[nodiscard]] const QString& title() const { return m_title; }
  void setTitle(const QString& title);
  [[nodiscard]] const QString& workingDirectory() const {
    return m_workingDirectory;
  }
  // The folder of the shell now, also without the shell integration.
  [[nodiscard]] QString currentDirectory() const;
  // Paste protection asks for confirmation for unsafe text.
  void pasteText(const QString& text);
  // Changes what the terminal starts. Returns false after the start.
  bool setStart(const QString& directory, const QString& command);
  // Writes to the program as typed, also before it starts.
  void writeInput(const QString& text);
  // The format for the frames of libghostty.
  [[nodiscard]] static QSurfaceFormat surfaceFormat();
  [[nodiscard]] ghostty_surface_config_s inheritedConfig(
      ghostty_surface_context_e context) const;
  void freeInheritedConfig(ghostty_surface_config_s& config) const;

  ghostty_clipboard_read_result_e readClipboard(ghostty_clipboard_e location,
                                               void* state,
                                               const char* const* mimes,
                                               size_t mimeCount,
                                               bool list);
  void confirmReadClipboard(const ghostty_clipboard_confirm_s* confirm,
                            void* state,
                            ghostty_clipboard_request_e request);
  void writeClipboard(ghostty_clipboard_e location,
                      const ghostty_clipboard_content_s* contents,
                      size_t count,
                      bool confirm);
  void requestClose(bool processAlive);
  [[nodiscard]] std::optional<bool> handleAction(
      const ghostty_action_s& action);
  bool runBindingAction(const QString& action);
  // True while Ghostty handles Ctrl+Tab or Ctrl+Shift+Tab.
  [[nodiscard]] bool handlesCtrlTab() const { return m_handlesCtrlTab; }
  [[nodiscard]] bool bellTitle() const { return m_bellTitle; }
  void setSplitDimmed(bool dimmed);
  void setSplitCount(int count);
  // Shows this terminal: its window, its tab, and focus.
  void present();

  // Accessibility: the shown text, and offsets into it.
  [[nodiscard]] QString accessibleText() const;
  [[nodiscard]] int accessibleCursor() const;
  [[nodiscard]] std::optional<std::pair<int, int>> accessibleSelection() const;
  [[nodiscard]] QRect accessibleCharacterRect(int offset) const;
  [[nodiscard]] int accessibleOffsetAt(const QPoint& position) const;

 signals:
  void focused();
  void titleChanged(const QString& title);
  void tabTitleChanged(const QString& title);
  void closeRequested(TerminalWidget* widget);
  void configChanged(ghostty_config_t config);
  void bellChanged();
  // The activity or silence monitor reported something.
  void outputAlerted();
  void surfaceClosing();
  void workingDirectoryChanged(const QString& directory);
  void dragRequested();
  void newTabRequested();

 protected:
  void initializeGL() override;
  void paintGL() override;
  void resizeGL(int width, int height) override;
  void resizeEvent(QResizeEvent* event) override;

  void keyPressEvent(QKeyEvent* event) override;
  void keyReleaseEvent(QKeyEvent* event) override;
  void inputMethodEvent(QInputMethodEvent* event) override;
  QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

  void mouseMoveEvent(QMouseEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dragMoveEvent(QDragMoveEvent* event) override;
  void dragLeaveEvent(QDragLeaveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void changeEvent(QEvent* event) override;
  void leaveEvent(QEvent* event) override;
  void focusInEvent(QFocusEvent* event) override;
  void focusOutEvent(QFocusEvent* event) override;
  bool focusNextPrevChild(bool next) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;
  bool event(QEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private slots:
  void cleanupContext();

 private:
  void createSurface();
  void writeBytes(const QByteArray& bytes);
  void destroySurface();
  void syncSurfaceMetrics();
  void requestFrame();
  bool sendKey(QKeyEvent* event, ghostty_input_action_e action);
  void sendMousePosition(const QPointF& position,
                         Qt::KeyboardModifiers modifiers);
  void setMouseShape(ghostty_action_mouse_shape_e shape);
  void setMouseVisible(bool visible);
  void applyMouseCursor();
  void updateMouseCursor();
  void scheduleSurfaceFocus(bool focused);
  // gtk-horizontal-tab-scroll: a horizontal touchpad scroll switches tabs.
  [[nodiscard]] bool switchesTabsByScroll() const;
  void scrollTabs(QPoint delta);
  void setupContextMenu();
  void showSearch(const char* needle);
  void updateSearchCount();
  void updateProgress(const ghostty_action_progress_report_s& progress);
  void commandFinished(const ghostty_action_command_finished_s& command);
  void updateScrollbar(const ghostty_action_scrollbar_s& scrollbar);
  void updateKeyState();
  void layoutOverlays();
  void ringBell();
  void updateSplitDimming();
  void showResizeOverlay();
  void clearBell();
  void updateDragHandle();
  void updateAccessibleText();
  // The cell grid in logical pixels, from the cursor position.
  struct Grid {
    double cellWidth;
    double cellHeight;
    double left;
    double top;
    int columns;
  };
  [[nodiscard]] std::optional<Grid> grid() const;
  // The local file or folder under the pointer, else the selected one.
  [[nodiscard]] QString pathAt(const QPoint& position) const;
  [[nodiscard]] int offsetOfCell(int row, int column) const;
  [[nodiscard]] QPoint cellOfOffset(int offset) const;
  void alertOutput(Notifications::Event event,
                   const QString& title,
                   const QString& body);
  [[nodiscard]] QString displayName() const;
  [[nodiscard]] TerminalWidget* draggedSurface(const QMimeData& mime) const;
  void showDropZone(const QPointF& position);
  [[nodiscard]] ghostty_action_split_direction_e dropDirection(
      const QPointF& position) const;

  static ghostty_input_mods_e modifiers(Qt::KeyboardModifiers modifiers);
  static ghostty_input_mouse_button_e mouseButton(Qt::MouseButton button);

  GhosttyApp* m_app;
  ghostty_surface_t m_surface = nullptr;
  ghostty_config_t m_appliedConfig = nullptr;
  ghostty_surface_config_s m_config{};
  FramePresenter m_presenter;
  bool m_contextRealized = false;
  bool m_composing = false;
  bool m_suppressLeftMouseRelease = false;
  bool m_focusFollowsMouse = false;
  bool m_focusUpdateScheduled = false;
  bool m_mouseVisible = true;
  bool m_mouseCursorQueued = false;
  ghostty_action_mouse_shape_e m_mouseShape = GHOSTTY_MOUSE_SHAPE_DEFAULT;
  std::optional<bool> m_pendingSurfaceFocus;
  QString m_title;
  QString m_workingDirectory;
  QByteArray m_workingDirectoryUtf8;
  QByteArray m_commandUtf8;
  QByteArray m_initialInputUtf8;
  QByteArray m_pendingInput;
  QSize m_cellSize;
  QFrame* m_searchFrame;
  QLineEdit* m_searchEdit;
  QLabel* m_searchCount;
  QLabel* m_statusOverlay;
  QFrame* m_bellBorder;
  QWidget* m_dimOverlay;
  QLabel* m_resizeOverlay;
  QTimer* m_resizeOverlayTimer;
  QLabel* m_dragHandle;
  OutputMonitor* m_outputMonitor;
  QTimer* m_accessibleTimer;
  mutable QString m_accessibleText;
  int m_accessibleCursor = -1;
  QWidget* m_dropZone;
  QPoint m_dragHandleStart;
  int m_splitCount = 1;
  uint16_t m_gridColumns = 0;
  uint16_t m_gridRows = 0;
  bool m_splitDimmed = false;
  bool m_bellTitle = false;
  QLabel* m_readonlyBadge;
  QLabel* m_keyStateBadge;
  QProgressBar* m_progressBar;
  QTimer* m_progressTimer;
  QScrollBar* m_scrollBar;
  QMenu* m_contextMenu = nullptr;
  QAction* m_notifyNextCommandAction = nullptr;
  QAction* m_showInFileManagerAction = nullptr;
  QAction* m_keepAwakeAction = nullptr;
  QPointer<InspectorWindow> m_inspectorWindow;
  QPointer<QMenu> m_webShortcutsMenu;
  QPointer<QObject> m_openWith;
  QPoint m_contextMenuPosition;
  bool m_contextMenuPending = false;
  int m_zoomDelta = 0;
  int m_tabScrollDelta = 0;
  QElapsedTimer m_tabScrollTime;
  bool m_handlesCtrlTab = false;
  QStringList m_keySequence;
  QStringList m_keyTables;
  uint64_t m_scrollMaximum = 0;
  qsizetype m_searchTotal = -1;
  qsizetype m_searchSelected = -1;
};
