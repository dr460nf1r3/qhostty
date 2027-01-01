#include "TerminalWidget.h"

#include "CellGrid.h"
#include "ClipboardBridge.h"
#include "CloseQuestion.h"
#include "CommandNotification.h"
#include "ConfigReader.h"
#include "DragMime.h"
#include "DropText.h"
#include "EmbeddedTabs.h"
#include "FileDrop.h"
#include "GhosttyApp.h"
#include "ImagePreview.h"
#include "InputCoordinates.h"
#include "InspectorWindow.h"
#include "KeyEventTranslation.h"
#include "LauncherProgress.h"
#include "MainWindow.h"
#include "MouseCursor.h"
#include "OpenWith.h"
#include "OutputMonitor.h"
#include "SearchBar.h"
#include "ShortcutTranslation.h"
#include "TabSearch.h"
#include "TabSet.h"
#include "TerminalAccessibleText.h"
#include "TerminalContextMenu.h"
#include "TerminalOverlays.h"
#include "TerminalProcess.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TextPicker.h"
#include "TouchInput.h"

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFocusEvent>
#include <QHideEvent>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QResizeEvent>
#include <QSaveFile>
#include <QShortcut>
#include <QShowEvent>
#include <QTimer>
#include <QTouchEvent>
#include <QUrl>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

namespace {
using namespace std::chrono_literals;

// An on-screen keyboard must not change what the user types.
constexpr Qt::InputMethodHints terminalInputHints =
#if QT_VERSION >= QT_VERSION_CHECK(6, 13, 0)
    Qt::ImhTerminal |
#endif
    Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase;

struct PopupInfo {
  TerminalWidget::Popup popup;
  QKeyCombination shortcut;
  const QMetaObject* metaObject;
  SearchPopup* (*create)(TerminalWidget* terminal, TerminalTab* tab);
};

const std::array popupInfos{
    PopupInfo{TerminalWidget::Popup::TextPicker,
              Qt::CTRL | Qt::SHIFT | Qt::Key_L, &TextPicker::staticMetaObject,
              [](TerminalWidget* terminal, TerminalTab* tab) -> SearchPopup* {
                return new TextPicker(terminal, tab);
              }},
    PopupInfo{
        TerminalWidget::Popup::TabSearch,
        Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_F,
        &TabSearch::staticMetaObject,
        [](TerminalWidget* terminal, TerminalTab* tab) -> SearchPopup* {
          const auto* window = qobject_cast<MainWindow*>(terminal->window());
          return new TabSearch(
              terminal,
              window != nullptr ? window->terminals() : tab->terminals(), tab);
        }},
};

const PopupInfo& popupInfo(TerminalWidget::Popup popup) {
  return *std::find_if(
      popupInfos.cbegin(), popupInfos.cend(),
      [popup](const PopupInfo& info) { return info.popup == popup; });
}

bool isPopupShortcut(QKeyCombination key) {
  return std::any_of(
      popupInfos.cbegin(), popupInfos.cend(),
      [key](const PopupInfo& info) { return info.shortcut == key; });
}

constexpr auto imagePreviewDelay = 250ms;

// Ghostty sends -1 for "none".
std::optional<qsizetype> matchNumber(qsizetype number) {
  return number < 0 ? std::nullopt : std::optional(number);
}

bool isCtrlTab(const QKeyEvent& event) {
  return event.modifiers().testFlag(Qt::ControlModifier) &&
         (event.key() == Qt::Key_Tab || event.key() == Qt::Key_Backtab);
}

// The text must live as long as the result.
ghostty_input_key_s keyInput(const QKeyEvent& event,
                             ghostty_input_action_e action,
                             const QByteArray& text) {
  const uint32_t unshifted = ghosttyUnshiftedCodepoint(event);
  const std::u32string codepoints = QString::fromUtf8(text).toStdU32String();
  const bool shiftConsumed = event.modifiers().testFlag(Qt::ShiftModifier) &&
                             unshifted != 0 && !codepoints.empty() &&
                             codepoints.front() != unshifted;

  ghostty_input_key_s key = {};
  key.action = action;
  key.mods = ghosttyModifiers(event);
  key.consumed_mods = shiftConsumed ? GHOSTTY_MODS_SHIFT : GHOSTTY_MODS_NONE;
  key.keycode = event.nativeScanCode();
  key.text = text.isEmpty() ? nullptr : text.constData();
  key.unshifted_codepoint = unshifted;
  key.logical_key = ghosttyLogicalKey(event);
  return key;
}
}  // namespace

TerminalWidget::TerminalWidget(GhosttyApp* app,
                               QWidget* parent,
                               qhostty::TerminalStart start)
    : QOpenGLWidget(parent),
      m_app(app),
      m_start(std::move(start)),
      m_appliedConfig(GhosttyConfig::clone(app->configFor(m_start.ownConfig))),
      m_overlays(new TerminalOverlays(this)),
      m_clipboard(new ClipboardBridge(this)),
      m_accessibleText(new TerminalAccessibleText(this)),
      m_outputMonitor(new OutputMonitor(this)),
      m_contextMenu(new TerminalContextMenu(app, this, m_outputMonitor)),
      m_imagePreview(new ImagePreview(this)),
      m_imagePreviewTimer(new QTimer(this)),
      m_touchInput(new TouchInput(this)) {
  setObjectName(QStringLiteral("qhostty-terminal"));
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setAttribute(Qt::WA_InputMethodEnabled, true);
  setInputMethodHints(terminalInputHints);
  setAcceptDrops(true);
  setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);

  m_focusFollowsMouse = configuredFocusFollowsMouse();

  m_imagePreviewTimer->setSingleShot(true);
  m_imagePreviewTimer->setInterval(imagePreviewDelay);
  connect(m_imagePreviewTimer, &QTimer::timeout, this, [this] {
    const QPoint position = QCursor::pos();
    m_imagePreview->show(fileUnder(mapFromGlobal(position)).path, position);
  });

  for (const PopupInfo& info : popupInfos) {
    auto* shortcut = new QShortcut(info.shortcut, this);
    shortcut->setContext(Qt::WidgetShortcut);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this,
            [this, popup = info.popup] { togglePopup(popup); });
  }

  m_overlays->setScrollbarEnabled(showsScrollbar());
  connectTouchInput();
  connectSearchBar();
  connect(m_overlays, &TerminalOverlays::restartRequested, this,
          &TerminalWidget::restart);
  connect(m_overlays, &TerminalOverlays::closeRequested, this,
          [this] { requestClose(false); });
  connect(m_overlays, &TerminalOverlays::dragStarted, this,
          &TerminalWidget::dragRequested);
  connect(m_overlays, &TerminalOverlays::scrollRequested, this,
          [this](quint64 row) {
            runBindingAction(QStringLiteral("scroll_to_row:%1").arg(row));
          });
  connect(m_overlays, &TerminalOverlays::progressChanged, this,
          [this](std::optional<int> percent) {
            m_app->launcherProgress()->set(this, percent);
          });
  connect(this, &TerminalWidget::commandStatusChanged, this,
          &TerminalWidget::updateProgramProgress);
  connect(m_outputMonitor, &OutputMonitor::activity, this, [this] {
    alertOutput(Notifications::Event::Activity, tr("Activity"),
                tr("New output in %1").arg(displayName()));
  });
  connect(m_outputMonitor, &OutputMonitor::silence, this, [this] {
    alertOutput(Notifications::Event::Silence, tr("Silence"),
                tr("No output in %1 for %2 seconds")
                    .arg(displayName())
                    .arg(OutputMonitor::silenceSeconds));
  });
  connect(m_outputMonitor, &OutputMonitor::backgroundOutput, this,
          &TerminalWidget::outputAlerted);
  m_app->registerSurface(this);
}

TerminalWidget::~TerminalWidget() {
  if (context() != nullptr) {
    disconnect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
               &TerminalWidget::cleanupContext);
  }
  emit surfaceClosing();
  destroySurface();
  m_app->unregisterSurface(this);
}

void TerminalWidget::setTitle(const QString& title) {
  m_title = title;
  emit titleChanged(m_title);
}

void TerminalWidget::connectSearchBar() {
  const auto run = [this](const char* action) {
    return [this, action] { runBindingAction(QString::fromLatin1(action)); };
  };
  const SearchBar* search = m_overlays->searchBar();
  connect(search, &SearchBar::needleChanged, this,
          [this](const QString& needle) {
            runBindingAction(QStringLiteral("search:") + needle);
          });
  connect(search, &SearchBar::nextRequested, this, run("navigate_search:next"));
  connect(search, &SearchBar::previousRequested, this,
          run("navigate_search:previous"));
  connect(search, &SearchBar::closeRequested, this, run("end_search"));
  connect(search, &SearchBar::unusedKeyPressed, this,
          &TerminalWidget::runKeybind);
}

bool TerminalWidget::hasRunningProcess() const {
  return m_surface != nullptr && ghostty_surface_needs_confirm_quit(m_surface);
}

QString TerminalWidget::foregroundName() const {
  const std::optional<int> pid = qhostty::commandPid(m_surface);
  return pid ? qhostty::processName(*pid) : QString();
}

qhostty::CommandStatus TerminalWidget::commandStatus() const {
  const qhostty::ProgramStatus* program = programStatus();
  return program == nullptr
             ? m_commandResult
             : (std::max)(m_commandResult, program->commandStatus());
}

QString TerminalWidget::statusText() const {
  const qhostty::ProgramStatus* program = programStatus();
  return program != nullptr && program->commandStatus() >= m_commandResult
             ? program->text()
             : qhostty::commandStatusLabel(m_commandResult);
}

void TerminalWidget::clearCommandResult() {
  m_commandResult = qhostty::CommandStatus::None;
  m_programs.removeResults();
  updateProgramProgress();
}

void TerminalWidget::updateProgramProgress() {
  const qhostty::ProgramStatus* program = programStatus();
  m_overlays->setProgramProgress(program != nullptr && showsProgress()
                                     ? program->progressReport()
                                     : std::nullopt);
}

void TerminalWidget::reportProgram(const qhostty::ProgramStatus& report) {
  if (m_programReports.add(report)) {
    QMetaObject::invokeMethod(this, &TerminalWidget::applyProgramReports,
                              Qt::QueuedConnection);
  }
}

void TerminalWidget::applyProgramReports() {
  for (const qhostty::ProgramStatus& report : m_programReports.take()) {
    m_programs.apply(report);
  }
  emit commandStatusChanged();
}

void TerminalWidget::clearProgramResults() {
  if (m_programs.removeResults()) {
    emit commandStatusChanged();
  }
}

void TerminalWidget::showChildExited(uint32_t exitCode) {
  if (m_programs.removeUnfinished()) {
    emit commandStatusChanged();
  }
  if (exitCode != 0 || m_start.successText.isEmpty()) {
    m_overlays->setExitCode(exitCode);
    return;
  }
  if (auto* owner = qobject_cast<MainWindow*>(window())) {
    owner->showToast(m_start.successText);
  }
  // Not now, because Ghostty still uses the surface.
  QMetaObject::invokeMethod(
      this, [this] { emit closeRequested(this); }, Qt::QueuedConnection);
}

void TerminalWidget::requestClose(bool processAlive) {
  if (!processAlive ||
      m_app->confirmClose(this, qhostty::CloseScope::Terminal,
                          [this] { return QList<TerminalWidget*>{this}; })) {
    emit closeRequested(this);
  }
}

std::optional<bool> TerminalWidget::handleAction(
    const ghostty_action_s& action) {
  switch (action.tag) {
    case GHOSTTY_ACTION_RENDER:
      update();
      return true;
    case GHOSTTY_ACTION_SET_TITLE:
      setTitle(QString::fromUtf8(action.action.set_title.title));
      return true;
    case GHOSTTY_ACTION_SET_TAB_TITLE:
      emit tabTitleChanged(
          QString::fromUtf8(action.action.set_tab_title.title));
      return true;
    case GHOSTTY_ACTION_PWD:
      m_start.directory = QString::fromUtf8(action.action.pwd.pwd);
      // The window title can show the working directory.
      emit titleChanged(m_title);
      emit workingDirectoryChanged(m_start.directory);
      return true;
    case GHOSTTY_ACTION_CELL_SIZE:
      return true;
    case GHOSTTY_ACTION_SIZE_LIMIT: {
      const qreal scale = (std::max)(1.0, devicePixelRatioF());
      const int extraWidth = contentsMargins().right();
      setMinimumSize(
          qCeil(action.action.size_limit.min_width / scale) + extraWidth,
          qCeil(action.action.size_limit.min_height / scale));
      if (action.action.size_limit.max_width > 0 &&
          action.action.size_limit.max_height > 0) {
        setMaximumSize(
            qFloor(action.action.size_limit.max_width / scale) + extraWidth,
            qFloor(action.action.size_limit.max_height / scale));
      }
      return true;
    }
    case GHOSTTY_ACTION_INITIAL_SIZE:
      if (auto* owner = qobject_cast<MainWindow*>(window());
          owner != nullptr &&
          m_start.context == GHOSTTY_SURFACE_CONTEXT_WINDOW) {
        owner->applyInitialSize(
            {static_cast<int>(action.action.initial_size.width) +
                 contentsMargins().right(),
             static_cast<int>(action.action.initial_size.height)});
      }
      return true;
    case GHOSTTY_ACTION_MOUSE_SHAPE:
      setMouseShape(action.action.mouse_shape);
      return true;
    case GHOSTTY_ACTION_MOUSE_VISIBILITY:
      setMouseVisible(action.action.mouse_visibility == GHOSTTY_MOUSE_VISIBLE);
      return true;
    case GHOSTTY_ACTION_RING_BELL:
      ringBell();
      return true;
    case GHOSTTY_ACTION_OPEN_URL: {
      const auto& url = action.action.open_url;
      const QString text =
          QString::fromUtf8(url.url, static_cast<qsizetype>(url.len));
      m_linkOpened = true;
      return m_clickedFile.path.isEmpty() ? openLink(text)
                                          : qhostty::openFile(m_clickedFile);
    }
    case GHOSTTY_ACTION_EXPORT_TERMINAL_IO: {
      const auto& data = action.action.export_terminal_io;
      if (data.contents == nullptr) {
        return false;
      }
      exportText({data.contents, static_cast<qsizetype>(data.len)});
      return true;
    }
    case GHOSTTY_ACTION_COPY_TITLE_TO_CLIPBOARD:
      QGuiApplication::clipboard()->setText(m_title);
      return true;
    case GHOSTTY_ACTION_MOUSE_OVER_LINK: {
      const auto& link = action.action.mouse_over_link;
      m_link =
          link.url == nullptr
              ? QString()
              : QString::fromUtf8(link.url, static_cast<qsizetype>(link.len));
      setToolTip(m_link);
      return true;
    }
    case GHOSTTY_ACTION_RENDERER_HEALTH:
      m_overlays->setRendererFailed(action.action.renderer_health !=
                                    GHOSTTY_RENDERER_HEALTH_HEALTHY);
      return true;
    case GHOSTTY_ACTION_SHOW_CHILD_EXITED:
      showChildExited(action.action.child_exited.exit_code);
      return true;
    case GHOSTTY_ACTION_INSPECTOR:
      toggleInspector(action.action.inspector);
      return true;
    case GHOSTTY_ACTION_RENDER_INSPECTOR:
      if (m_inspectorWindow == nullptr) {
        return false;
      }
      m_inspectorWindow->requestRender();
      return true;
    case GHOSTTY_ACTION_START_SEARCH:
      m_overlays->searchBar()->open(
          QString::fromUtf8(action.action.start_search.needle));
      m_overlays->layout();
      updateSplitDimming();
      return true;
    case GHOSTTY_ACTION_END_SEARCH:
      m_overlays->searchBar()->hide();
      m_overlays->layout();
      updateSplitDimming();
      setFocus(Qt::OtherFocusReason);
      return true;
    case GHOSTTY_ACTION_SEARCH_TOTAL:
      m_overlays->searchBar()->setTotal(
          matchNumber(action.action.search_total.total));
      return true;
    case GHOSTTY_ACTION_SEARCH_SELECTED:
      m_overlays->searchBar()->setSelected(
          matchNumber(action.action.search_selected.selected));
      return true;
    case GHOSTTY_ACTION_SHOW_ON_SCREEN_KEYBOARD:
      QGuiApplication::inputMethod()->show();
      return true;
    case GHOSTTY_ACTION_CONFIG_CHANGE:
      return applyConfig(action.action.config_change.config);
    case GHOSTTY_ACTION_SCROLLBAR:
      m_overlays->setScrollbar(action.action.scrollbar);
      return true;
    case GHOSTTY_ACTION_PROGRESS_REPORT:
      if (showsProgress()) {
        m_overlays->setProgress(action.action.progress_report);
      }
      return true;
    case GHOSTTY_ACTION_READONLY:
      m_overlays->setReadOnly(action.action.readonly == GHOSTTY_READONLY_ON);
      return true;
    case GHOSTTY_ACTION_KEY_SEQUENCE:
      if (action.action.key_sequence.active) {
        m_keySequence.append(
            ghosttyTriggerText(action.action.key_sequence.trigger));
      } else {
        m_keySequence.clear();
      }
      m_overlays->setKeyState(m_keyTables, m_keySequence);
      return true;
    case GHOSTTY_ACTION_KEY_TABLE:
      updateKeyTables(action.action.key_table);
      return true;
    case GHOSTTY_ACTION_COMMAND_FINISHED:
      commandFinished(action.action.command_finished);
      return true;
    case GHOSTTY_ACTION_SELECTION_CHANGED:
    case GHOSTTY_ACTION_COLOR_CHANGE:
      return true;
    default:
      return std::nullopt;
  }
}

bool TerminalWidget::applyConfig(ghostty_config_t config) {
  GhosttyConfig applied = GhosttyConfig::clone(config);
  if (!applied) {
    return false;
  }
  m_appliedConfig = std::move(applied);
  m_focusFollowsMouse = configuredFocusFollowsMouse();
  updateSplitDimming();
  updateDragHandle();
  if (!showsProgress()) {
    m_overlays->clearProgress();
  }
  updateProgramProgress();
  m_overlays->setScrollbarEnabled(showsScrollbar());
  emit configChanged(this->config());
  return true;
}

bool TerminalWidget::configuredFocusFollowsMouse() const {
  return qhostty::configValue<bool>(config(), "focus-follows-mouse")
      .value_or(false);
}

bool TerminalWidget::showsProgress() const {
  return qhostty::configValue<bool>(config(), "progress-style").value_or(true);
}

bool TerminalWidget::showsScrollbar() const {
  return qhostty::configText(config(), "scrollbar") != "never";
}

void TerminalWidget::updateKeyTables(const ghostty_action_key_table_s& change) {
  switch (change.tag) {
    case GHOSTTY_KEY_TABLE_ACTIVATE:
      m_keyTables.append(
          QString::fromUtf8(change.value.activate.name,
                            static_cast<qsizetype>(change.value.activate.len)));
      break;
    case GHOSTTY_KEY_TABLE_DEACTIVATE:
      if (!m_keyTables.isEmpty()) {
        m_keyTables.removeLast();
      }
      break;
    case GHOSTTY_KEY_TABLE_DEACTIVATE_ALL:
      m_keyTables.clear();
      break;
    default:
      break;
  }
  m_overlays->setKeyState(m_keyTables, m_keySequence);
}

void TerminalWidget::toggleInspector(ghostty_action_inspector_e mode) {
  const bool visible =
      m_inspectorWindow != nullptr && m_inspectorWindow->isVisible();
  if (mode == GHOSTTY_INSPECTOR_HIDE ||
      (mode == GHOSTTY_INSPECTOR_TOGGLE && visible)) {
    if (m_inspectorWindow != nullptr) {
      m_inspectorWindow->hide();
    }
    return;
  }
  if (m_inspectorWindow == nullptr) {
    m_inspectorWindow = new InspectorWindow(this, window());
  }
  m_inspectorWindow->setToggleShortcut(
      qhostty::shortcutForAction(config(), QStringLiteral("inspector:toggle")));
  m_inspectorWindow->show();
  m_inspectorWindow->raise();
  m_inspectorWindow->activateWindow();
}

void TerminalWidget::exportText(const QByteArray& text) {
  auto* dialog = new QFileDialog(this, tr("Export terminal data"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  dialog->selectFile(QStringLiteral("terminal.txt"));
  connect(dialog, &QFileDialog::fileSelected, this,
          [this, text](const QString& path) {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) ||
                file.write(text) != text.size() || !file.commit()) {
              auto* error =
                  new QMessageBox(QMessageBox::Warning, tr("Export failed"),
                                  file.errorString(), QMessageBox::Ok, this);
              error->setAttribute(Qt::WA_DeleteOnClose);
              error->open();
            }
          });
  dialog->open();
}

void TerminalWidget::initializeGL() {
  connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
          &TerminalWidget::cleanupContext, Qt::DirectConnection);
  realize();
}

void TerminalWidget::realize() {
  const bool dmabuf = m_presenter.initialize(context());
  m_contextRealized = true;
  const bool recreated = m_surface != nullptr;
  if (m_surface == nullptr) {
    // Ghostty makes its own context current while it creates the surface.
    doneCurrent();
    createSurface();
    makeCurrent();
  }
  if (m_surface != nullptr) {
    ghostty_surface_report_presentation_health(
        m_surface, dmabuf ? GHOSTTY_RENDERER_HEALTH_HEALTHY
                          : GHOSTTY_RENDERER_HEALTH_UNHEALTHY);
    if (recreated) {
      requestFrame();
    }
  }

  syncSurfaceMetrics();
}

void TerminalWidget::paintGL() {
  if (m_surface == nullptr || !m_contextRealized) {
    return;
  }

  ghostty_frame_s frame = {};
  if (ghostty_surface_take_frame(m_surface, &frame) &&
      !m_presenter.update(frame)) {
    qWarning("Cannot import a DMABUF frame, using CPU frames");
    ghostty_surface_report_presentation_health(
        m_surface, GHOSTTY_RENDERER_HEALTH_UNHEALTHY);
    requestFrame();
  }

  m_accessibleText->contentChanged();

  const qreal scale = devicePixelRatioF();
  m_presenter.paint(defaultFramebufferObject(),
                    QSize(qRound(width() * scale), qRound(height() * scale)));
}

void TerminalWidget::resizeGL(int, int) {
  syncSurfaceMetrics();
}

void TerminalWidget::resizeEvent(QResizeEvent* event) {
  QOpenGLWidget::resizeEvent(event);
  m_overlays->layout();
  // Show the overlay after Ghostty has the new size.
  QTimer::singleShot(0, this, &TerminalWidget::showResizeOverlay);
}

void TerminalWidget::showResizeOverlay() {
  if (m_surface == nullptr) {
    return;
  }
  const ghostty_surface_size_s size = ghostty_surface_size(m_surface);
  if (size.columns == 0 || size.rows == 0 ||
      (size.columns == m_gridColumns && size.rows == m_gridRows)) {
    return;
  }
  const bool first = m_gridColumns == 0;
  m_gridColumns = size.columns;
  m_gridRows = size.rows;

  const QByteArrayView mode = qhostty::configText(config(), "resize-overlay");
  if (mode == "never" || (mode != "always" && first)) {
    return;
  }
  m_overlays->showGridSize(size, config());
}

void TerminalWidget::keyPressEvent(QKeyEvent* event) {
  clearBell();
  clearProgramResults();
  updateImagePreview(event->key() == Qt::Key_Control && underMouse()
                         ? Qt::ControlModifier
                         : Qt::NoModifier);
  const ghostty_input_action_e action =
      event->isAutoRepeat() ? GHOSTTY_ACTION_REPEAT : GHOSTTY_ACTION_PRESS;
  const bool handled = sendKey(event, action);
  if (handled || event->key() == Qt::Key_Tab ||
      event->key() == Qt::Key_Backtab) {
    event->accept();
    return;
  }
  QOpenGLWidget::keyPressEvent(event);
}

void TerminalWidget::keyReleaseEvent(QKeyEvent* event) {
  hideImagePreview();
  if (!ghosttyShouldSendKeyRelease(*event)) {
    event->accept();
    return;
  }
  if (sendKey(event, GHOSTTY_ACTION_RELEASE)) {
    event->accept();
  } else {
    QOpenGLWidget::keyReleaseEvent(event);
  }
}

void TerminalWidget::inputMethodEvent(QInputMethodEvent* event) {
  if (m_surface == nullptr) {
    return;
  }

  // The commit replaces the old preedit text and comes before the new one.
  const QByteArray commit = event->commitString().toUtf8();
  if (!commit.isEmpty()) {
    ghostty_surface_preedit(m_surface, nullptr, 0);
    const QList<QPointer<TerminalWidget>> peers = inputPeers();
    typeText(commit);
    for (const QPointer<TerminalWidget>& peer : peers) {
      if (peer != nullptr) {
        peer->typeText(commit);
      }
    }
  }

  const QByteArray preedit = event->preeditString().toUtf8();
  m_composing = !preedit.isEmpty();
  if (m_surface != nullptr) {
    ghostty_surface_preedit(m_surface, preedit.constData(),
                            static_cast<uintptr_t>(preedit.size()));
    // The candidate window follows the cursor.
    updateMicroFocus(Qt::ImCursorRectangle);
  }
  event->accept();
}

QVariant TerminalWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
  if (query == Qt::ImCursorRectangle && m_surface != nullptr) {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
    ghostty_surface_ime_point(m_surface, &x, &y, &width, &height);
    const qreal scale = (std::max)(1.0, devicePixelRatioF());
    // y is the bottom of the cursor. Only the width is in device pixels.
    return QRectF(x, y - height, width / scale, height);
  }

  return QOpenGLWidget::inputMethodQuery(query);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent* event) {
  // Not from a text field, such as the search bar or the command palette.
  if (m_focusFollowsMouse && !hasFocus() &&
      qobject_cast<QLineEdit*>(QApplication::focusWidget()) == nullptr) {
    setFocus(Qt::MouseFocusReason);
  }
  sendMousePosition(event->position(), event->modifiers());
  updateImagePreview(event->modifiers());
  event->accept();
}

void TerminalWidget::mousePressEvent(QMouseEvent* event) {
  hideImagePreview();
  const bool hadFocus = containsFocus();
  if (event->button() == Qt::LeftButton) {
    m_pressPosition = event->position().toPoint();
    m_suppressLeftMouseRelease = !hadFocus;
  } else if (event->button() == Qt::RightButton) {
    m_contextMenuPending = false;
  }
  setFocus(Qt::MouseFocusReason);

  if (event->button() == Qt::LeftButton && !hadFocus) {
    event->accept();
    return;
  }
  if (m_surface != nullptr) {
    sendMousePosition(event->position(), event->modifiers());
    const bool consumed = ghostty_surface_mouse_button(
        m_surface, GHOSTTY_MOUSE_PRESS, ghosttyMouseButton(event->button()),
        ghosttyModifiers(event->modifiers()));
    if (event->button() == Qt::RightButton && !consumed) {
      m_contextMenuPosition = event->globalPosition().toPoint();
      m_contextMenuPending = true;
    }
  }
  event->accept();
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && m_suppressLeftMouseRelease) {
    m_suppressLeftMouseRelease = false;
    event->accept();
    return;
  }
  if (m_surface != nullptr) {
    sendMousePosition(event->position(), event->modifiers());
    // The action for the link must not read the terminal.
    m_linkOpened = false;
    if (event->button() == Qt::LeftButton &&
        event->modifiers().testFlag(Qt::ControlModifier)) {
      m_clickedFile = fileUnder(event->position().toPoint());
    }
    ghostty_surface_mouse_button(m_surface, GHOSTTY_MOUSE_RELEASE,
                                 ghosttyMouseButton(event->button()),
                                 ghosttyModifiers(event->modifiers()));
    openClickedFile(*event);
  }
  if (event->button() == Qt::RightButton && m_contextMenuPending) {
    m_contextMenuPending = false;
    m_contextMenu->popupAt(m_contextMenuPosition);
  }
  event->accept();
}

// Ghostty finds no link in a name without a folder, such as in the output of
// ls.
void TerminalWidget::openClickedFile(const QMouseEvent& event) {
  const qhostty::FileLocation file = std::exchange(m_clickedFile, {});
  const int distance =
      (event.position().toPoint() - m_pressPosition).manhattanLength();
  if (!file.path.isEmpty() && !m_linkOpened &&
      event.modifiers() == Qt::ControlModifier &&
      distance < QApplication::startDragDistance() && m_surface != nullptr &&
      !ghostty_surface_mouse_captured(m_surface)) {
    qhostty::openFile(file);
  }
}

bool TerminalWidget::switchesTabsByScroll() const {
  return qhostty::configValue<bool>(config(), "gtk-horizontal-tab-scroll")
      .value_or(true);
}

void TerminalWidget::scrollTabs(QPoint delta) {
  // The distance and the timeout are the same as in GTK Ghostty.
  constexpr int distance = 120;
  constexpr auto timeout = 500ms;
  if (!m_tabScrollTime.isValid() ||
      std::chrono::milliseconds(m_tabScrollTime.elapsed()) > timeout) {
    m_tabScrollDelta = 0;
  }
  m_tabScrollTime.start();
  // Ignore the sideways part of a vertical scroll.
  if (std::abs(delta.x()) <= std::abs(delta.y())) {
    return;
  }
  m_tabScrollDelta += delta.x();
  if (std::abs(m_tabScrollDelta) >= distance) {
    const bool next = m_tabScrollDelta > 0;
    m_tabScrollDelta = 0;
    runBindingAction(next ? QStringLiteral("next_tab")
                          : QStringLiteral("previous_tab"));
  }
}

void TerminalWidget::wheelEvent(QWheelEvent* event) {
  hideImagePreview();
  if (m_surface == nullptr) {
    return;
  }

  // As in Konsole, Ctrl and the wheel change the font size.
  if ((event->modifiers() & ~Qt::KeypadModifier) == Qt::ControlModifier) {
    m_zoomDelta += event->angleDelta().y();
    const int steps = m_zoomDelta / QWheelEvent::DefaultDeltasPerStep;
    m_zoomDelta %= QWheelEvent::DefaultDeltasPerStep;
    if (steps != 0) {
      zoom(steps);
    }
    event->accept();
    return;
  }
  m_zoomDelta = 0;

  // On X11, the unit of pixelDelta depends on the driver.
  static const bool x11 =
      QGuiApplication::platformName() == QStringLiteral("xcb");
  QPoint pixelDelta = x11 ? QPoint() : event->pixelDelta();
  QPoint angleDelta = event->angleDelta();
  if (pixelDelta.x() != 0 && switchesTabsByScroll()) {
    scrollTabs(pixelDelta);
    pixelDelta.setX(0);
    angleDelta.setX(0);
  }
  const GhosttyScroll scroll =
      ghosttyScroll(pixelDelta, angleDelta, devicePixelRatioF());
  if (!scroll.delta.isNull()) {
    ghostty_surface_mouse_scroll(m_surface, scroll.delta.x(), scroll.delta.y(),
                                 scroll.precise ? 1 : 0);
  }
  event->accept();
}

void TerminalWidget::dragEnterEvent(QDragEnterEvent* event) {
  dragMoveEvent(event);
}

void TerminalWidget::dragMoveEvent(QDragMoveEvent* event) {
  const QMimeData& mime = *event->mimeData();
  if (mime.hasFormat(QString::fromLatin1(qhostty::surfaceMimeType))) {
    if (draggedSurface(mime) == nullptr) {
      event->ignore();
      m_overlays->hideDropZone();
      return;
    }
    showDropZone(event->position());
    event->acceptProposedAction();
    return;
  }
  if (mime.hasUrls() || mime.hasText()) {
    event->acceptProposedAction();
  }
}

void TerminalWidget::dragLeaveEvent(QDragLeaveEvent* event) {
  m_overlays->hideDropZone();
  QOpenGLWidget::dragLeaveEvent(event);
}

TerminalWidget* TerminalWidget::draggedSurface(const QMimeData& mime) const {
  auto* source =
      qhostty::dragPointer<TerminalWidget>(mime, qhostty::surfaceMimeType);
  if (source == nullptr || source == this || !m_app->hasSurface(source)) {
    return nullptr;
  }
  if (TerminalTab::tabOf(source) == nullptr ||
      TerminalTab::tabOf(this) == nullptr) {
    return nullptr;
  }
  return source;
}

ghostty_action_split_direction_e TerminalWidget::dropDirection(
    const QPointF& position) const {
  // The nearest edge, relative to the size of the terminal.
  const double x = position.x() / (std::max)(1, width()) - 0.5;
  const double y = position.y() / (std::max)(1, height()) - 0.5;
  if (std::abs(x) > std::abs(y)) {
    return x < 0 ? GHOSTTY_SPLIT_DIRECTION_LEFT : GHOSTTY_SPLIT_DIRECTION_RIGHT;
  }
  return y < 0 ? GHOSTTY_SPLIT_DIRECTION_UP : GHOSTTY_SPLIT_DIRECTION_DOWN;
}

void TerminalWidget::showDropZone(const QPointF& position) {
  const int halfWidth = width() / 2;
  const int halfHeight = height() / 2;
  QRect zone;
  switch (dropDirection(position)) {
    case GHOSTTY_SPLIT_DIRECTION_LEFT:
      zone = QRect(0, 0, halfWidth, height());
      break;
    case GHOSTTY_SPLIT_DIRECTION_RIGHT:
      zone = QRect(halfWidth, 0, width() - halfWidth, height());
      break;
    case GHOSTTY_SPLIT_DIRECTION_UP:
      zone = QRect(0, 0, width(), halfHeight);
      break;
    default:
      zone = QRect(0, halfHeight, width(), height() - halfHeight);
      break;
  }
  m_overlays->showDropZone(zone);
}

void TerminalWidget::dropEvent(QDropEvent* event) {
  m_overlays->hideDropZone();
  if (event->mimeData()->hasFormat(
          QString::fromLatin1(qhostty::surfaceMimeType))) {
    TerminalWidget* source = draggedSurface(*event->mimeData());
    TerminalTab* tab = TerminalTab::tabOf(this);
    if (source != nullptr && tab != nullptr &&
        tab->moveTerminal(source, this, dropDirection(event->position()))) {
      event->acceptProposedAction();
    }
    return;
  }

  const QMimeData& mime = *event->mimeData();
  const QString text = ghosttyDropText(mime);
  if (m_surface == nullptr || text.isEmpty()) {
    return;
  }
  if (qhostty::hasOnlyLocalFiles(mime)) {
    qhostty::showFileDropMenu(this, *event);
  } else {
    pasteText(text);
  }
  event->acceptProposedAction();
  setFocus(Qt::OtherFocusReason);
}

QString TerminalWidget::currentDirectory() const {
  const QString directory = qhostty::shellDirectory(m_surface);
  return directory.isEmpty() ? m_start.directory : directory;
}

void TerminalWidget::pasteText(const QString& text) {
  if (m_surface == nullptr) {
    return;
  }
  const QByteArray utf8 = text.toUtf8();
  ghostty_surface_paste_text(m_surface, utf8.constData(),
                             static_cast<uintptr_t>(utf8.size()));
}

void TerminalWidget::changeEvent(QEvent* event) {
  if (event->type() == QEvent::PaletteChange) {
    m_app->paletteChanged();
  }
  QOpenGLWidget::changeEvent(event);
}

void TerminalWidget::leaveEvent(QEvent* event) {
  hideImagePreview();
  if (m_surface != nullptr && QGuiApplication::mouseButtons() == Qt::NoButton) {
    ghostty_surface_mouse_pos(
        m_surface, -1, -1,
        ghosttyModifiers(QGuiApplication::keyboardModifiers()));
  }
  QOpenGLWidget::leaveEvent(event);
}

void TerminalWidget::focusInEvent(QFocusEvent* event) {
  clearBell();
  clearProgramResults();
  m_app->notifications()->dismiss(this);
  m_outputMonitor->reset();
  scheduleSurfaceFocus(true);
  emit focused();
  QOpenGLWidget::focusInEvent(event);
}

void TerminalWidget::focusOutEvent(QFocusEvent* event) {
  hideImagePreview();
  scheduleSurfaceFocus(false);
  QOpenGLWidget::focusOutEvent(event);
}

bool TerminalWidget::focusNextPrevChild(bool) {
  // Tab and Backtab are terminal input, not Qt focus traversal.
  return false;
}

void TerminalWidget::showEvent(QShowEvent* event) {
  if (m_surface != nullptr) {
    ghostty_surface_set_occlusion(m_surface, true);
  }
  QOpenGLWidget::showEvent(event);
}

void TerminalWidget::hideEvent(QHideEvent* event) {
  if (m_surface != nullptr) {
    ghostty_surface_set_occlusion(m_surface, false);
  }
  QOpenGLWidget::hideEvent(event);
}

void TerminalWidget::connectTouchInput() {
  setAttribute(Qt::WA_AcceptTouchEvents);
  connect(m_touchInput, &TouchInput::tapped, this,
          [this](const QPointF& position) {
            const QPointF global = mapToGlobal(position);
            QMouseEvent press(QEvent::MouseButtonPress, position, global,
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(this, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, position, global,
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(this, &release);
          });
  connect(m_touchInput, &TouchInput::longPressed, this,
          [this](const QPointF& position) {
            setFocus(Qt::MouseFocusReason);
            m_contextMenu->popupAt(mapToGlobal(position).toPoint());
          });
  connect(m_touchInput, &TouchInput::scrolled, this,
          [this](const QPointF& position, const QPointF& delta) {
            if (m_surface != nullptr) {
              // The text follows the finger.
              sendMousePosition(position, Qt::NoModifier);
              ghostty_surface_mouse_scroll(m_surface, 0,
                                           delta.y() * devicePixelRatioF(), 1);
            }
          });
  connect(m_touchInput, &TouchInput::zoomed, this, &TerminalWidget::zoom);
}

bool TerminalWidget::handleTouch(QTouchEvent* event) {
  // Qt then sends mouse events to the scrollbar, the search bar or a button.
  const bool isOnChild =
      event->type() == QEvent::TouchBegin &&
      childAt(event->points().constFirst().position().toPoint()) != nullptr;
  const bool handled = !isOnChild && m_touchInput->handle(*event);
  event->setAccepted(handled);
  return handled;
}

void TerminalWidget::zoom(int steps) {
  runBindingAction(QStringLiteral("%1_font_size:%2")
                       .arg(steps > 0 ? QStringLiteral("increase")
                                      : QStringLiteral("decrease"))
                       .arg(std::abs(steps)));
}

bool TerminalWidget::event(QEvent* event) {
  switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
      return handleTouch(static_cast<QTouchEvent*>(event));
    case QEvent::ToolTip:
      if (m_imagePreview->isVisible()) {
        return true;
      }
      break;
    default:
      break;
  }
  // The scrollbar changes the contents margins.
  if (event->type() == QEvent::DevicePixelRatioChange ||
      event->type() == QEvent::ContentsRectChange) {
    syncSurfaceMetrics();
  }
  if (event->type() == QEvent::ShortcutOverride) {
    // A keybind of the user has priority.
    if (const auto* key = static_cast<QKeyEvent*>(event);
        isPopupShortcut(key->keyCombination()) && hasKeybind(*key)) {
      event->accept();
      return true;
    }
    // Only a host application has more shortcuts.
    if (EmbeddedTabs* tabs = EmbeddedTabs::of(this);
        tabs != nullptr &&
        tabs->overridesShortcut(static_cast<QKeyEvent*>(event))) {
      event->accept();
      return true;
    }
  }
  return QOpenGLWidget::event(event);
}

void TerminalWidget::cleanupContext() {
  if (!m_contextRealized || context() == nullptr) {
    return;
  }

  makeCurrent();
  m_presenter.release();
  m_contextRealized = false;
  doneCurrent();
}

void TerminalWidget::createSurface() {
  m_directoryUtf8 = m_start.directory.toUtf8();
  m_commandUtf8 = m_start.command.toUtf8();
  const QByteArray initialInput = m_start.initialInput.toUtf8();
  ghostty_surface_config_s config = ghostty_surface_config_new();
  config.platform_tag = GHOSTTY_PLATFORM_EGL;
  config.platform.egl.display = FramePresenter::eglDisplay(context());
  config.userdata = this;
  config.scale_factor = devicePixelRatioF();
  config.font_size = m_start.fontSize;
  config.working_directory =
      m_directoryUtf8.isEmpty() ? nullptr : m_directoryUtf8.constData();
  config.command =
      m_commandUtf8.isEmpty() ? nullptr : m_commandUtf8.constData();
  config.initial_input =
      initialInput.isEmpty() ? nullptr : initialInput.constData();
  config.wait_after_command =
      m_start.waitAfterCommand || !m_start.successText.isEmpty();
  config.context = m_start.context;

  // Qt can change the environment, for example when it activates a window.
  ghostty_sync_environ();
  {
    const qhostty::ConfigScope scope(m_app->handle(), m_start.ownConfig);
    m_surface = ghostty_surface_new(m_app->handle(), &config);
  }
  if (m_surface == nullptr) {
    qCritical("Failed to create Ghostty surface");
    return;
  }
  m_app->applyBackgroundOpacity(this);
  writeBytes(std::exchange(m_pendingInput, {}));
}

QSurfaceFormat TerminalWidget::surfaceFormat() {
  QSurfaceFormat format;
  format.setRenderableType(QSurfaceFormat::OpenGL);
  format.setVersion(4, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  format.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
  // Windows need an alpha channel for background-opacity.
  format.setAlphaBufferSize(8);
  return format;
}

bool TerminalWidget::setStart(const QString& directory,
                              const QString& command) {
  if (m_surface != nullptr) {
    return false;
  }
  if (!directory.isEmpty()) {
    m_start.directory = directory;
  }
  if (!command.isEmpty()) {
    m_start.command = command;
  }
  return true;
}

void TerminalWidget::writeInput(const QString& text) {
  if (m_surface == nullptr) {
    m_pendingInput += text.toUtf8();
  } else {
    writeBytes(text.toUtf8());
  }
}

void TerminalWidget::writeBytes(const QByteArray& bytes) {
  if (bytes.isEmpty()) {
    return;
  }
  // ghostty_surface_text pastes, but control characters must arrive as typed.
  runBindingAction(QStringLiteral("text:\\x") +
                   QString::fromLatin1(bytes.toHex(' '))
                       .replace(u' ', QStringLiteral("\\x")));
}

void TerminalWidget::typeText(const QByteArray& text) {
  if (m_surface == nullptr) {
    return;
  }
  // A key event without a key. ghostty_surface_text would paste the text.
  ghostty_input_key_s key = {};
  key.action = GHOSTTY_ACTION_PRESS;
  key.text = text.constData();
  ghostty_surface_key(m_surface, key);
}

void TerminalWidget::restart() {
  if (m_surface == nullptr || !ghostty_surface_process_exited(m_surface) ||
      context() == nullptr) {
    return;
  }
  emit surfaceClosing();
  destroySurface();
  m_overlays->setExitCode(std::nullopt);
  m_overlays->clearProgress();
  m_programs.clear();
  emit commandStatusChanged();
  // The first terminal of a window sets the size of the window.
  m_start.context = GHOSTTY_SURFACE_CONTEXT_TAB;
  makeCurrent();
  realize();
  doneCurrent();
  scheduleSurfaceFocus(hasFocus());
  update();
}

void TerminalWidget::destroySurface() {
  if (m_contextRealized && context() != nullptr && context()->isValid()) {
    makeCurrent();
    m_presenter.release();
    doneCurrent();
  }
  m_contextRealized = false;

  if (m_surface == nullptr) {
    return;
  }

  ghostty_surface_free(m_surface);
  m_surface = nullptr;
}

void TerminalWidget::requestFrame() {
  // The renderer draws a full frame when the surface becomes visible.
  ghostty_surface_set_occlusion(m_surface, false);
  ghostty_surface_set_occlusion(m_surface, isVisible());
}

void TerminalWidget::syncSurfaceMetrics() {
  if (m_surface == nullptr) {
    return;
  }

  const qreal scale = (std::max)(1.0, devicePixelRatioF());
  ghostty_surface_set_content_scale(m_surface, scale, scale);
  ghostty_surface_set_size(m_surface, qRound(contentsRect().width() * scale),
                           qRound(height() * scale));
}

bool TerminalWidget::hasKeybind(const QKeyEvent& event) const {
  ghostty_binding_flags_e flags = {};
  const QByteArray text =
      ghosttyKeyText(event, ghosttyUnshiftedCodepoint(event));
  return m_surface != nullptr &&
         ghostty_surface_key_is_binding(
             m_surface, keyInput(event, GHOSTTY_ACTION_PRESS, text), &flags);
}

bool TerminalWidget::sendKey(QKeyEvent* event, ghostty_input_action_e action) {
  if (m_surface == nullptr) {
    return false;
  }

  const QByteArray text =
      ghosttyKeyText(*event, ghosttyUnshiftedCodepoint(*event));
  ghostty_input_key_s key = keyInput(*event, action, text);
  key.composing = m_composing;

  const QList<QPointer<TerminalWidget>> peers = inputPeers();
  ghostty_binding_flags_e flags = {};
  const bool isShortcut =
      ghostty_surface_key_is_binding(m_surface, key, &flags);
  const bool isConditional = (flags & GHOSTTY_BINDING_FLAGS_PERFORMABLE) != 0;

  // The key can close this terminal.
  const QPointer<TerminalWidget> self = this;
  m_handlesCtrlTab = isCtrlTab(*event);
  m_runsUserInput = true;
  const bool handled = ghostty_surface_key(m_surface, key);
  if (self != nullptr) {
    m_handlesCtrlTab = false;
    m_runsUserInput = false;
  }

  // The shortcuts, and the release of their keys, are only for this terminal.
  const bool ranShortcut =
      isShortcut && (!isConditional || self == nullptr ||
                     ghostty_surface_ran_keybind(m_surface));
  if (self != nullptr && action != GHOSTTY_ACTION_RELEASE) {
    m_shortcutScanCode = ranShortcut ? key.keycode : 0;
  }
  if (ranShortcut || (self != nullptr && action == GHOSTTY_ACTION_RELEASE &&
                      m_shortcutScanCode == key.keycode)) {
    return handled;
  }
  for (const QPointer<TerminalWidget>& peer : peers) {
    if (peer != nullptr && peer->m_surface != nullptr) {
      ghostty_surface_key(peer->m_surface, key);
    }
  }
  return handled;
}

void TerminalWidget::runKeybind(QKeyEvent* event) {
  if (m_surface == nullptr) {
    return;
  }
  const QByteArray text =
      ghosttyKeyText(*event, ghosttyUnshiftedCodepoint(*event));
  const ghostty_input_key_s key = keyInput(
      *event,
      event->isAutoRepeat() ? GHOSTTY_ACTION_REPEAT : GHOSTTY_ACTION_PRESS,
      text);

  ghostty_binding_flags_e flags = {};
  if (!ghostty_surface_key_is_binding(m_surface, key, &flags)) {
    return;
  }
  // Ghostty also types the key if the keybind is "unconsumed:", or if it is
  // "performable:" and does nothing.
  const bool canType = (flags & GHOSTTY_BINDING_FLAGS_CONSUMED) == 0 ||
                       (flags & GHOSTTY_BINDING_FLAGS_PERFORMABLE) != 0;
  const bool wasReadOnly =
      canType && ghostty_surface_set_readonly(m_surface, true);

  // The keybind can close this terminal.
  const QPointer<TerminalWidget> self = this;
  m_handlesCtrlTab = isCtrlTab(*event);
  m_runsUserInput = true;
  ghostty_surface_key(m_surface, key);
  if (self == nullptr) {
    return;
  }
  m_handlesCtrlTab = false;
  m_runsUserInput = false;
  if (canType && m_surface != nullptr) {
    ghostty_surface_set_readonly(m_surface, wasReadOnly);
  }
}

QList<QPointer<TerminalWidget>> TerminalWidget::inputPeers() const {
  QList<QPointer<TerminalWidget>> peers;
  for (TerminalWidget* peer : TabSet::inputPeers(this)) {
    peers.append(peer);
  }
  return peers;
}

void TerminalWidget::shareText(const QString& text) {
  const QByteArray bytes = text.toUtf8();
  if (bytes.isEmpty()) {
    return;
  }
  for (const QPointer<TerminalWidget>& peer : inputPeers()) {
    if (peer != nullptr && peer->m_surface != nullptr) {
      ghostty_surface_text(peer->m_surface, bytes.constData(),
                           static_cast<uintptr_t>(bytes.size()));
    }
  }
}

void TerminalWidget::sharePaste(const QString& text) {
  for (const QPointer<TerminalWidget>& peer : inputPeers()) {
    if (peer != nullptr) {
      peer->pasteText(text);
    }
  }
}

void TerminalWidget::setContainerMark(const QString& text) {
  m_overlays->setContainerMark(text);
}

void TerminalWidget::setInputScope(TerminalTab::InputScope scope) {
  switch (scope) {
    case TerminalTab::InputScope::Terminal:
      m_overlays->setInputMark({});
      break;
    case TerminalTab::InputScope::Tab:
      m_overlays->setInputMark(tr("Typing in all splits"));
      break;
    case TerminalTab::InputScope::Window:
      m_overlays->setInputMark(tr("Typing in all tabs"));
      break;
  }
}

void TerminalWidget::sendMousePosition(
    const QPointF& position,
    Qt::KeyboardModifiers keyboardModifiers) {
  if (m_surface != nullptr) {
    // Ghostty applies the scale itself.
    ghostty_surface_mouse_pos(m_surface, position.x(), position.y(),
                              ghosttyModifiers(keyboardModifiers));
  }
}

void TerminalWidget::setMouseShape(ghostty_action_mouse_shape_e shape) {
  m_mouseShape = shape;
  applyMouseCursor();
}

void TerminalWidget::setMouseVisible(bool visible) {
  m_mouseVisible = visible;
  applyMouseCursor();
}

void TerminalWidget::applyMouseCursor() {
  // Programs can change the shape many times in one write, for example tmux
  // with mouse mode on. Apply the result once per event loop pass, and only
  // when it changes, so Wayland gets at most one cursor request.
  if (m_mouseCursorQueued) {
    return;
  }
  m_mouseCursorQueued = true;
  QMetaObject::invokeMethod(this, &TerminalWidget::updateMouseCursor,
                            Qt::QueuedConnection);
}

void TerminalWidget::updateMouseCursor() {
  m_mouseCursorQueued = false;
  const Qt::CursorShape shape =
      m_mouseVisible ? qhostty::cursorShape(m_mouseShape) : Qt::BlankCursor;
  if (!testAttribute(Qt::WA_SetCursor) || cursor().shape() != shape) {
    setCursor(shape);
  }
}

void TerminalWidget::scheduleSurfaceFocus(bool focused) {
  m_pendingSurfaceFocus = focused;
  if (m_focusUpdateScheduled) {
    return;
  }
  m_focusUpdateScheduled = true;
  QTimer::singleShot(0, this, [this] {
    m_focusUpdateScheduled = false;
    if (!m_pendingSurfaceFocus.has_value()) {
      return;
    }
    const bool focused = m_pendingSurfaceFocus.value();
    m_pendingSurfaceFocus.reset();
    if (m_surface != nullptr) {
      ghostty_surface_set_focus(m_surface, focused);
    }
  });
}

bool TerminalWidget::runBindingAction(const QString& action) {
  if (m_surface == nullptr) {
    return false;
  }
  const QByteArray bytes = action.toUtf8();
  // The action can close this terminal.
  const QPointer<TerminalWidget> self = this;
  m_runsUserInput = true;
  const bool performed = ghostty_surface_binding_action(
      m_surface, bytes.constData(), static_cast<uintptr_t>(bytes.size()));
  if (self != nullptr) {
    m_runsUserInput = false;
  }
  return performed;
}

void TerminalWidget::commandFinished(
    const ghostty_action_command_finished_s& command) {
  // Negative means that the shell did not report the code.
  m_commandResult = command.exit_code < 0    ? qhostty::CommandStatus::None
                    : command.exit_code == 0 ? qhostty::CommandStatus::Succeeded
                                             : qhostty::CommandStatus::Failed;
  m_programs.removeUnfinished();
  emit commandStatusChanged();
  const bool notifyNext = m_contextMenu->takeNotifyNextCommand();
  const QByteArrayView mode =
      qhostty::configText(config(), "notify-on-command-finish");
  if (mode.isNull() ||
      (!notifyNext &&
       (mode == "never" || (mode == "unfocused" && containsFocus())))) {
    return;
  }
  const uint64_t threshold =
      qhostty::configValue<uint64_t>(config(), "notify-on-command-finish-after")
          .value_or(0);
  if (command.duration <= threshold) {
    return;
  }

  // The bits of notify-on-command-finish-action.
  constexpr unsigned bell = 1U << 0U;
  constexpr unsigned notify = 1U << 1U;
  const unsigned actions = qhostty::configValue<unsigned>(
                               config(), "notify-on-command-finish-action")
                               .value_or(0);
  if ((actions & bell) != 0) {
    ringBell();
  }
  if ((actions & notify) != 0) {
    m_app->sendNotification(Notifications::Event::CommandFinished, this,
                            qhostty::commandTitle(command),
                            qhostty::commandBody(command));
  }
}

bool TerminalWidget::containsFocus() const {
  const QWidget* focus = QApplication::focusWidget();
  return focus != nullptr && (focus == this || isAncestorOf(focus));
}

void TerminalWidget::ringBell() {
  constexpr unsigned system = 1U << 0U;
  constexpr unsigned audio = 1U << 1U;
  constexpr unsigned attention = 1U << 2U;
  constexpr unsigned title = 1U << 3U;
  constexpr unsigned border = 1U << 4U;
  const unsigned features =
      qhostty::configValue<unsigned>(config(), "bell-features")
          .value_or(attention | title);

  if ((features & system) != 0) {
    QApplication::beep();
  }
  if ((features & audio) != 0) {
    constexpr double defaultVolume = 0.5;
    const auto path = qhostty::configValue<ghostty_config_path_s>(
        config(), "bell-audio-path");
    if (path && path->path != nullptr && path->path[0] != '\0') {
      m_app->playSound(
          QString::fromUtf8(path->path),
          qhostty::configValue<double>(config(), "bell-audio-volume")
              .value_or(defaultVolume));
    }
  }
  if ((features & attention) != 0 && !window()->isActiveWindow()) {
    QApplication::alert(window());
  }
  if (!hasFocus() || !window()->isActiveWindow()) {
    m_app->sendNotification(Notifications::Event::Bell, this, tr("Bell"),
                            displayName());
  }
  if ((features & border) != 0) {
    m_overlays->setBellVisible(true);
  }
  if ((features & title) != 0 && !m_bellTitle) {
    m_bellTitle = true;
    emit bellChanged();
  }
}

void TerminalWidget::clearBell() {
  m_overlays->setBellVisible(false);
  if (m_bellTitle) {
    m_bellTitle = false;
    emit bellChanged();
  }
}

void TerminalWidget::setSplitDimmed(bool dimmed) {
  m_splitDimmed = dimmed;
  updateSplitDimming();
}

void TerminalWidget::present() {
  auto* owner = qobject_cast<MainWindow*>(window());
  if (owner == nullptr) {
    return;
  }
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_PRESENT_TERMINAL;
  (void)owner->handleAction(this, action);
}

QString TerminalWidget::displayName() const {
  return m_title.isEmpty() ? tr("Terminal") : m_title;
}

void TerminalWidget::alertOutput(Notifications::Event event,
                                 const QString& title,
                                 const QString& body) {
  if (hasFocus() && window()->isActiveWindow()) {
    m_outputMonitor->reset();
    return;
  }
  if (EmbeddedTabs* tabs = EmbeddedTabs::of(this);
      tabs == nullptr || !tabs->forwardAlert(event)) {
    m_app->sendNotification(event, this, title, body);
  }
  emit outputAlerted();
}

qhostty::FileLocation TerminalWidget::fileUnder(const QPoint& position) const {
  const std::optional<qhostty::CellGrid> cells =
      qhostty::CellGrid::of(m_surface, devicePixelRatioF());
  if (!cells || !contentsRect().contains(position)) {
    return {};
  }
  const double column = (position.x() - cells->left) / cells->cellWidth;
  const double row = (position.y() - cells->top) / cells->cellHeight;
  if (column >= 0 && column < cells->columns && row >= 0) {
    return qhostty::linkedFile(
        m_link, qhostty::viewportText(m_surface),
        qhostty::viewportOffset(m_surface, static_cast<uint32_t>(column),
                                static_cast<uint32_t>(row)),
        currentDirectory());
  }
  return {};
}

qhostty::FileLocation TerminalWidget::fileAt(const QPoint& position) const {
  const qhostty::FileLocation file = fileUnder(position);
  if (!file.path.isEmpty()) {
    return file;
  }
  return qhostty::localFile(qhostty::selectionText(m_surface).trimmed(),
                            currentDirectory());
}

void TerminalWidget::updateImagePreview(Qt::KeyboardModifiers modifiers) {
  if (modifiers == Qt::ControlModifier && m_surface != nullptr) {
    m_imagePreviewTimer->start();
  } else {
    hideImagePreview();
  }
}

void TerminalWidget::hideImagePreview() {
  m_imagePreviewTimer->stop();
  m_imagePreview->hide();
}

void TerminalWidget::setSplitCount(int count) {
  m_splitCount = count;
  updateDragHandle();
}

void TerminalWidget::setHeaderVisible(bool visible) {
  m_headerVisible = visible;
  updateDragHandle();
}

QKeySequence TerminalWidget::popupShortcut(Popup popup) {
  return popupInfo(popup).shortcut;
}

void TerminalWidget::togglePopup(Popup popup) {
  const PopupInfo& info = popupInfo(popup);
  const bool isOpen =
      m_popup != nullptr && m_popup->metaObject() == info.metaObject;
  if (m_popup != nullptr) {
    m_popup->close();
  }
  TerminalTab* tab = TerminalTab::tabOf(this);
  if (isOpen || tab == nullptr) {
    return;
  }
  m_popup = info.create(this, tab);
  m_popup->raise();
  m_popup->show();
}

void TerminalWidget::showMatch(const QString& text, quint64 row) {
  m_overlays->searchBar()->open(text);
  runBindingAction(QStringLiteral("search:") + text);
  runBindingAction(QStringLiteral("scroll_to_row:") + QString::number(row));
}

bool TerminalWidget::openLink(const QString& link) {
  const qhostty::FileLocation file =
      qhostty::localFile(link, currentDirectory());
  return file.path.isEmpty() ? QDesktopServices::openUrl(QUrl(link))
                             : qhostty::openFile(file);
}

void TerminalWidget::showContextMenu(const QPoint& globalPosition) {
  m_contextMenu->popupAt(globalPosition);
}

void TerminalWidget::updateDragHandle() {
  const QByteArrayView mode = qhostty::configText(config(), "drag-handle");
  m_overlays->setDragHandleVisible(
      !m_headerVisible &&
      (mode == "always" || (mode != "never" && m_splitCount > 1)));
}

void TerminalWidget::updateSplitDimming() {
  constexpr double defaultOpacity = 0.7;
  const double opacity =
      qhostty::configValue<double>(config(), "unfocused-split-opacity")
          .value_or(defaultOpacity);
  // As in GTK: not while searching.
  if (!m_splitDimmed || !m_overlays->searchBar()->isHidden() ||
      opacity >= 1.0) {
    m_overlays->setDimming({});
    return;
  }
  QColor fill = qhostty::configColor(config(), "unfocused-split-fill")
                    .value_or(qhostty::configColor(config(), "background")
                                  .value_or(QColor(Qt::black)));
  fill.setAlphaF(static_cast<float>(1.0 - opacity));
  m_overlays->setDimming(fill);
}
