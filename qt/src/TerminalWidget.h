#pragma once

#include "OwnConfig.h"

#include "FileLocation.h"
#include "FramePresenter.h"
#include "GhosttyConfig.h"
#include "Notifications.h"
#include "TerminalTab.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QKeySequence>
#include <QList>
#include <QOpenGLWidget>
#include <QPoint>
#include <QPointer>
#include <QStringList>
#include <QSurfaceFormat>

#include <ghostty_ext.h>

#include <optional>

class ClipboardBridge;
class GhosttyApp;
class ImagePreview;
class InspectorWindow;
class LinkPicker;
class OutputMonitor;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFocusEvent;
class QHideEvent;
class QInputMethodEvent;
class QKeyEvent;
class QMimeData;
class QMouseEvent;
class QResizeEvent;
class QShowEvent;
class QTimer;
class QTouchEvent;
class QWheelEvent;
class TerminalAccessibleText;
class TerminalContextMenu;
class TerminalOverlays;
class TouchInput;

class TerminalWidget final : public QOpenGLWidget {
  Q_OBJECT

 public:
  explicit TerminalWidget(GhosttyApp* app,
                          QWidget* parent = nullptr,
                          const ghostty_surface_config_s* baseConfig = nullptr,
                          qhostty::OwnConfigPointer ownConfig = nullptr);
  ~TerminalWidget() override;

  [[nodiscard]] ghostty_surface_t surface() const { return m_surface; }
  [[nodiscard]] ghostty_config_t config() const {
    return m_appliedConfig.handle();
  }
  // The options of this terminal only, or null.
  [[nodiscard]] const qhostty::OwnConfigPointer& ownConfig() const {
    return m_ownConfig;
  }
  [[nodiscard]] const QString& title() const { return m_title; }
  void setTitle(const QString& title);
  [[nodiscard]] const QString& workingDirectory() const {
    return m_workingDirectory;
  }
  // The folder of the shell now, also without the shell integration.
  [[nodiscard]] QString currentDirectory() const;
  // The command instead of the shell, or empty.
  [[nodiscard]] QString startCommand() const {
    return QString::fromUtf8(m_commandUtf8);
  }
  // Paste protection asks for confirmation for unsafe text.
  void pasteText(const QString& text);
  // Changes what the terminal starts. Returns false after the start.
  bool setStart(const QString& directory, const QString& command);
  [[nodiscard]] OutputMonitor* outputMonitor() const { return m_outputMonitor; }
  // Writes to the program as typed, also before it starts.
  void writeInput(const QString& text);
  // The format for the frames of libghostty.
  [[nodiscard]] static QSurfaceFormat surfaceFormat();
  [[nodiscard]] ghostty_surface_config_s inheritedConfig(
      ghostty_surface_context_e context) const;
  void freeInheritedConfig(ghostty_surface_config_s& config) const;

  [[nodiscard]] ClipboardBridge* clipboard() const { return m_clipboard; }
  // The name of the program that would end when the terminal closes. Empty if
  // there is none, or if it is not known.
  [[nodiscard]] QStringList runningPrograms() const;
  void requestClose(bool processAlive);
  [[nodiscard]] std::optional<bool> handleAction(
      const ghostty_action_s& action);
  bool runBindingAction(const QString& action);
  // True while Ghostty handles Ctrl+Tab or Ctrl+Shift+Tab.
  [[nodiscard]] bool handlesCtrlTab() const { return m_handlesCtrlTab; }
  [[nodiscard]] bool bellTitle() const { return m_bellTitle; }
  // Marks the terminal while its input goes to others.
  void setInputScope(TerminalTab::InputScope scope);
  // True while a key or an action of the user runs.
  [[nodiscard]] bool runsUserInput() const { return m_runsUserInput; }
  // Pastes the text into the other terminals that get this input.
  void shareText(const QString& text);
  // The same, but each terminal applies its paste protection.
  void sharePaste(const QString& text);
  void setSplitDimmed(bool dimmed);
  void setSplitCount(int count);
  [[nodiscard]] int splitCount() const { return m_splitCount; }
  // The header of a split replaces the drag handle.
  void setHeaderVisible(bool visible);
  // Lists the links on the screen.
  void showLinkPicker();
  [[nodiscard]] static QKeySequence linkPickerShortcut();
  // Opens a web address, or a file in its application.
  bool openLink(const QString& link);
  void showContextMenu(const QPoint& globalPosition);
  // Shows this terminal: its window, its tab, and focus.
  void present();

  [[nodiscard]] TerminalAccessibleText* accessibleText() const {
    return m_accessibleText;
  }
  // The local file or folder at a position, else the selected one.
  [[nodiscard]] qhostty::FileLocation fileAt(const QPoint& position) const;

 signals:
  void focused();
  void titleChanged(const QString& title);
  void tabTitleChanged(const QString& title);
  void closeRequested(TerminalWidget* widget);
  void configChanged(ghostty_config_t config);
  void bellChanged();
  // A monitor reported something, or there is output in a background tab.
  void outputAlerted();
  void surfaceClosing();
  void workingDirectoryChanged(const QString& directory);
  void dragRequested();
  void newTabRequested();
  void newWindowRequested();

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

 private slots:
  void cleanupContext();

 private:
  // Prepares the context of the widget and starts the terminal if necessary.
  void realize();
  void createSurface();
  // Starts the shell or command again after it ended.
  void restart();
  void writeBytes(const QByteArray& bytes);
  // Text from an input method, which does not belong to a key.
  void typeText(const QByteArray& text);
  void destroySurface();
  void syncSurfaceMetrics();
  void requestFrame();
  bool sendKey(QKeyEvent* event, ghostty_input_action_e action);
  [[nodiscard]] bool hasKeybind(const QKeyEvent& event) const;
  // Runs the keybind of the key, if any. The key never goes to the program.
  void runKeybind(QKeyEvent* event);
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
  void connectSearchBar();
  bool applyConfig(ghostty_config_t config);
  [[nodiscard]] bool configuredFocusFollowsMouse() const;
  [[nodiscard]] bool showsProgress() const;
  [[nodiscard]] bool showsScrollbar() const;
  // True if this widget or a part of it has the focus.
  [[nodiscard]] bool containsFocus() const;
  void updateKeyTables(const ghostty_action_key_table_s& change);
  void toggleInspector(ghostty_action_inspector_e mode);
  void exportText(const QByteArray& text);
  void commandFinished(const ghostty_action_command_finished_s& command);
  void ringBell();
  void updateSplitDimming();
  void showResizeOverlay();
  void clearBell();
  void updateDragHandle();
  void alertOutput(Notifications::Event event,
                   const QString& title,
                   const QString& body);
  [[nodiscard]] QString displayName() const;
  [[nodiscard]] QList<QPointer<TerminalWidget>> inputPeers() const;
  [[nodiscard]] qhostty::FileLocation fileUnder(const QPoint& position) const;
  void openClickedFile(const QMouseEvent& event);
  // Ctrl over the path of an image shows a preview.
  void updateImagePreview(Qt::KeyboardModifiers modifiers);
  void hideImagePreview();
  void connectTouchInput();
  bool handleTouch(QTouchEvent* event);
  void zoom(int steps);
  [[nodiscard]] TerminalWidget* draggedSurface(const QMimeData& mime) const;
  void showDropZone(const QPointF& position);
  [[nodiscard]] ghostty_action_split_direction_e dropDirection(
      const QPointF& position) const;

  GhosttyApp* m_app;
  const qhostty::OwnConfigPointer m_ownConfig;
  // The configuration of this terminal, after conditions such as the theme.
  GhosttyConfig m_appliedConfig;
  TerminalOverlays* m_overlays;
  ClipboardBridge* m_clipboard;
  TerminalAccessibleText* m_accessibleText;
  OutputMonitor* m_outputMonitor;
  TerminalContextMenu* m_contextMenu;
  ImagePreview* m_imagePreview;
  QTimer* m_imagePreviewTimer;
  TouchInput* m_touchInput;
  QPointer<InspectorWindow> m_inspectorWindow;
  QPointer<LinkPicker> m_linkPicker;

  ghostty_surface_t m_surface = nullptr;
  ghostty_surface_config_s m_config = {};
  FramePresenter m_presenter;
  bool m_contextRealized = false;

  QString m_title;
  QString m_workingDirectory;
  // These bytes must live as long as m_config.
  QByteArray m_workingDirectoryUtf8;
  QByteArray m_commandUtf8;
  QByteArray m_initialInputUtf8;
  // Input from before the surface exists.
  QByteArray m_pendingInput;

  bool m_composing = false;
  bool m_handlesCtrlTab = false;
  bool m_runsUserInput = false;
  // The key of the last shortcut.
  uint32_t m_shortcutScanCode = 0;
  QStringList m_keySequence;
  QStringList m_keyTables;

  bool m_focusFollowsMouse = false;
  bool m_focusUpdateScheduled = false;
  std::optional<bool> m_pendingSurfaceFocus = std::nullopt;

  // The URL or path under the pointer while Ctrl is pressed.
  QString m_link;
  // The file under the pointer when Ctrl+click opens a link.
  qhostty::FileLocation m_clickedFile;
  bool m_linkOpened = false;
  QPoint m_pressPosition;
  bool m_suppressLeftMouseRelease = false;
  bool m_mouseVisible = true;
  bool m_mouseCursorQueued = false;
  ghostty_action_mouse_shape_e m_mouseShape = GHOSTTY_MOUSE_SHAPE_DEFAULT;
  QPoint m_contextMenuPosition;
  bool m_contextMenuPending = false;
  int m_zoomDelta = 0;
  int m_tabScrollDelta = 0;
  QElapsedTimer m_tabScrollTime;

  int m_splitCount = 1;
  bool m_headerVisible = false;
  uint16_t m_gridColumns = 0;
  uint16_t m_gridRows = 0;
  bool m_splitDimmed = false;
  bool m_bellTitle = false;
};
