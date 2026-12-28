#include "ClipboardPreview.h"
#include "GhosttyApp.h"
#include "InputCoordinates.h"
#include "InspectorWindow.h"
#include "MainWindow.h"
#include "ScreenTexts.h"
#include "SearchBar.h"
#include "TerminalOverlays.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TerminalWidget.h"
#include "TestSupport.h"
#include "TextPicker.h"
#include "TouchInput.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QWheelEvent>
#include <QtTest>

#include <chrono>
#include <csignal>
#include <cstring>
#include <optional>

namespace {

QStringList bindingActions(const QMenu* menu) {
  QStringList result;
  for (const QAction* action : menu->actions()) {
    if (action->data().isValid()) {
      result.append(action->data().toString());
    }
    if (action->menu() != nullptr) {
      result.append(bindingActions(action->menu()));
    }
  }
  return result;
}

}  // namespace

class TerminalTest final : public QObject {
  Q_OBJECT

 private slots:
  void routesTerminalStateActions();
  void showsFirstRowAtTop();
  void searches();
  void keepsSearchKeysFromTerminal();
  void startsSearch();
  void keepsExitStatus();
  void restartsAfterExit();
  void scalesScrolling();
  void zoomsWithCtrlWheel();
  void recognizesTouchGestures();
  void exportsOutput();
  void listsLinks();
  void listsTexts();
  void hintsToInputMethods();
  void typesInputMethodText();
  void keepsTabAsTerminalInput();
};

void TerminalTest::routesTerminalStateActions() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  QVERIFY(terminal != nullptr);

  ghostty_action_s action = {};
  ghostty_config_t previousConfig = terminal->config();
  action.tag = GHOSTTY_ACTION_CONFIG_CHANGE;
  action.action.config_change.config = ghostty.config();
  QVERIFY(terminal->handleAction(action).value_or(false));
  QVERIFY(terminal->config() != nullptr);
  QVERIFY(terminal->config() != previousConfig);

  action = {};
  action.tag = GHOSTTY_ACTION_READONLY;
  action.action.readonly = GHOSTTY_READONLY_ON;
  QVERIFY(terminal->handleAction(action).value_or(false));
  auto* readonly =
      terminal->findChild<QLabel*>(QStringLiteral("qhostty-readonly"));
  QVERIFY(readonly != nullptr);
  QVERIFY(!readonly->isHidden());

  action = {};
  action.tag = GHOSTTY_ACTION_SCROLLBAR;
  action.action.scrollbar = {100, 20, 10};
  QVERIFY(terminal->handleAction(action).value_or(false));
  auto* scrollbar =
      terminal->findChild<QScrollBar*>(QStringLiteral("qhostty-scrollbar"));
  QVERIFY(scrollbar != nullptr);
  QVERIFY(!scrollbar->isHidden());
  QCOMPARE(scrollbar->value(), 20);

  // The terminal and the scrollbar do not overlap.
  QCOMPARE(scrollbar->geometry().left(), terminal->contentsRect().right() + 1);
  const QRect withScrollbar = terminal->contentsRect();
  QVERIFY(withScrollbar.width() < terminal->width());
  action.action.scrollbar = {10, 0, 10};
  QVERIFY(terminal->handleAction(action).value_or(false));
  QVERIFY(scrollbar->isHidden());
  QCOMPARE(terminal->contentsRect(), withScrollbar);

  QVERIFY(changeConfig(terminal, "scrollbar = never\n"));
  QVERIFY(scrollbar->isHidden());
  QCOMPARE(terminal->contentsRect(), terminal->rect());

  action = {};
  action.tag = GHOSTTY_ACTION_KEY_SEQUENCE;
  action.action.key_sequence.active = true;
  action.action.key_sequence.trigger.tag = GHOSTTY_TRIGGER_UNICODE;
  action.action.key_sequence.trigger.key.unicode = 'g';
  action.action.key_sequence.trigger.mods = GHOSTTY_MODS_CTRL;
  QVERIFY(terminal->handleAction(action).value_or(false));
  auto* keyState =
      terminal->findChild<QLabel*>(QStringLiteral("qhostty-key-state"));
  QVERIFY(keyState != nullptr);
  QVERIFY(!keyState->isHidden());
  QVERIFY(keyState->text().contains(QStringLiteral("Ctrl+g")));

  action = {};
  action.tag = GHOSTTY_ACTION_PROGRESS_REPORT;
  action.action.progress_report.state = GHOSTTY_PROGRESS_STATE_SET;
  action.action.progress_report.progress = 42;
  QVERIFY(terminal->handleAction(action).value_or(false));
  auto* progress =
      terminal->findChild<QProgressBar*>(QStringLiteral("qhostty-progress"));
  QVERIFY(progress != nullptr);
  bool progressEnabled = true;
  ghostty_config_get(ghostty.config(), &progressEnabled, "progress-style",
                     std::strlen("progress-style"));
  QCOMPARE(!progress->isHidden(), progressEnabled);
  if (progressEnabled) {
    QCOMPARE(progress->value(), 42);
  }

  action = {};
  action.tag = GHOSTTY_ACTION_INSPECTOR;
  action.action.inspector = GHOSTTY_INSPECTOR_SHOW;
  QVERIFY(terminal->handleAction(action).value_or(false));
  auto* inspector = window.findChild<InspectorWindow*>();
  QVERIFY(inspector != nullptr);
  action.action.inspector = GHOSTTY_INSPECTOR_HIDE;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QVERIFY(inspector->isHidden());
  action.action.inspector = GHOSTTY_INSPECTOR_SHOW;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QVERIFY(QTest::qWaitForWindowActive(inspector));
  QTest::keyClick(inspector, Qt::Key_I,
                  Qt::ControlModifier | Qt::ShiftModifier);
  QVERIFY(inspector->isHidden());

  auto* contextMenu = terminal->findChild<QMenu*>(
      QStringLiteral("qhostty-context-menu"), Qt::FindDirectChildrenOnly);
  QVERIFY(contextMenu != nullptr);
  QCOMPARE(bindingActions(contextMenu),
           QStringList({QStringLiteral("copy_to_clipboard"),
                        QStringLiteral("paste_from_clipboard"),
                        QStringLiteral("clear_screen"),
                        QStringLiteral("reset"),
                        QStringLiteral("prompt_surface_title"),
                        QStringLiteral("new_split:up"),
                        QStringLiteral("new_split:down"),
                        QStringLiteral("new_split:left"),
                        QStringLiteral("new_split:right"),
                        QStringLiteral("new_split:auto"),
                        QStringLiteral("close_surface"),
                        QStringLiteral("prompt_tab_title"),
                        QStringLiteral("new_tab"),
                        QStringLiteral("close_tab"),
                        QStringLiteral("toggle_tab_overview"),
                        QStringLiteral("new_window"),
                        QStringLiteral("close_window"),
                        QStringLiteral("undo"),
                        QStringLiteral("redo"),
                        QStringLiteral("open_config"),
                        QStringLiteral("reload_config"),
                        QStringLiteral("open_config:settings")}));
  QVERIFY(QMetaObject::invokeMethod(contextMenu, "aboutToShow"));
  const QAction* copy = contextMenu->actions().constFirst();
  QVERIFY(!copy->isEnabled());
  // The menu shows the keybind. A second look does not add it again.
  // Ghostty does not report this one to toolkits, because it is performable.
  const QString copyText = QStringLiteral("Copy\tCtrl+Shift+C");
  QCOMPARE(copy->text(), copyText);
  QVERIFY(QMetaObject::invokeMethod(contextMenu, "aboutToShow"));
  QCOMPARE(copy->text(), copyText);
  auto* notifyNext = terminal->findChild<QAction*>(
      QStringLiteral("qhostty-notify-next-command"));
  QVERIFY(notifyNext != nullptr);
  QVERIFY(notifyNext->isCheckable());
  notifyNext->setChecked(true);
  action = {};
  action.tag = GHOSTTY_ACTION_COMMAND_FINISHED;
  action.action.command_finished = {-1, 0};
  QVERIFY(terminal->handleAction(action).value_or(false));
  QVERIFY(!notifyNext->isChecked());

  const auto setMouseShape = [terminal](ghostty_action_mouse_shape_e shape) {
    ghostty_action_s change = {};
    change.tag = GHOSTTY_ACTION_MOUSE_SHAPE;
    change.action.mouse_shape = shape;
    return terminal->handleAction(change).value_or(false);
  };
  const auto setMouseVisibility =
      [terminal](ghostty_action_mouse_visibility_e visibility) {
        ghostty_action_s change = {};
        change.tag = GHOSTTY_ACTION_MOUSE_VISIBILITY;
        change.action.mouse_visibility = visibility;
        return terminal->handleAction(change).value_or(false);
      };
  QVERIFY(setMouseShape(GHOSTTY_MOUSE_SHAPE_TEXT));
  // Cursor changes apply once per event loop pass, as the last one wins.
  QVERIFY(setMouseShape(GHOSTTY_MOUSE_SHAPE_POINTER));
  QVERIFY(setMouseShape(GHOSTTY_MOUSE_SHAPE_TEXT));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::IBeamCursor);

  QVERIFY(setMouseVisibility(GHOSTTY_MOUSE_HIDDEN));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::BlankCursor);

  QVERIFY(setMouseShape(GHOSTTY_MOUSE_SHAPE_POINTER));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::BlankCursor);

  QVERIFY(setMouseVisibility(GHOSTTY_MOUSE_VISIBLE));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::PointingHandCursor);

  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_TAB;
  QVERIFY(!terminal->handleAction(action).has_value());
}

// The renderer of Ghostty and the presenter must agree on the order of the
// rows.
void TerminalTest::showsFirstRowAtTop() {
  // Qt Test handles this signal, but Ghostty has to ignore it when a program
  // ends.
  std::signal(SIGPIPE, SIG_IGN);
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const QString command = QStringLiteral(
      R"(printf '\033[48;2;0;200;0m\033[K\n\033[K\n\033[K\n\033[0m'; exec sleep 60)");
  MainWindow window(&ghostty, nullptr, {.command = command});
  window.resize(600, 500);
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto isGreen = [terminal](int y) {
    const QImage frame = terminal->grabFramebuffer();
    const QColor color =
        frame.pixelColor(frame.width() / 2, y < 0 ? frame.height() + y : y);
    return color.green() > 150 && color.red() < 100 && color.blue() < 100;
  };
  // Inside the first row. If the text arrives before the first resize, the
  // reflow leaves the second row only partly green.
  constexpr int distance = 10;
  // The first frame can take long without a graphics card.
  constexpr std::chrono::seconds timeout(30);
  const auto describe = [terminal] {
    const QImage frame = terminal->grabFramebuffer();
    return QStringLiteral("Frame %1x%2, first color %3, text: %4")
        .arg(frame.width())
        .arg(frame.height())
        .arg(frame.pixelColor(frame.width() / 2, distance).name(),
             qhostty::viewportText(terminal->surface()));
  };
  QTRY_VERIFY2_WITH_TIMEOUT(isGreen(distance) || isGreen(-distance),
                            qPrintable(describe()), timeout);
  QVERIFY(isGreen(distance));
  QVERIFY(!isGreen(-distance));
}

void TerminalTest::searches() {
  SearchBar search;
  QSignalSpy next(&search, &SearchBar::nextRequested);
  QSignalSpy previous(&search, &SearchBar::previousRequested);
  QSignalSpy closed(&search, &SearchBar::closeRequested);
  QSignalSpy changed(&search, &SearchBar::needleChanged);
  search.open(QStringLiteral("needle"));
  // Ghostty only passes the text on, so the field starts the search.
  QCOMPARE(changed.size(), 1);
  QCOMPARE(changed.takeFirst().at(0).toString(), QStringLiteral("needle"));
  auto* edit = search.findChild<QLineEdit*>();
  auto* count = search.findChild<QLabel*>();
  QCOMPARE(edit->text(), QStringLiteral("needle"));

  search.setTotal(3);
  QCOMPARE(count->text(), QStringLiteral("–/3"));
  // Ghostty counts from 0.
  search.setSelected(0);
  QCOMPARE(count->text(), QStringLiteral("1/3"));
  search.setSelected(std::nullopt);
  const QColor base = edit->palette().color(QPalette::Base);
  search.setTotal(0);
  QCOMPARE(count->text(), QStringLiteral("No matches"));
  QVERIFY(edit->palette().color(QPalette::Base) != base);
  search.setTotal(3);
  search.setSelected(0);
  QCOMPARE(edit->palette().color(QPalette::Base), base);
  // The search still runs.
  search.open({});
  search.open(QStringLiteral("needle"));
  QCOMPARE(changed.size(), 0);
  QCOMPARE(count->text(), QStringLiteral("1/3"));
  search.hide();
  search.open({});
  QCOMPARE(edit->text(), QStringLiteral("needle"));
  QVERIFY(count->text().isEmpty());
  QCOMPARE(changed.size(), 1);

  QTest::keyClick(edit, Qt::Key_Return);
  QTest::keyClick(edit, Qt::Key_Return, Qt::ShiftModifier);
  QTest::keyClick(edit, Qt::Key_Escape);
  QCOMPARE(next.size(), 1);
  QCOMPARE(previous.size(), 1);
  QCOMPARE(closed.size(), 1);
}

void TerminalTest::keepsSearchKeysFromTerminal() {
  QLineEdit terminal;
  SearchBar search(&terminal);
  auto* edit = search.findChild<QLineEdit*>();
  QStringList unused;
  connect(&search, &SearchBar::unusedKeyPressed, this,
          [&unused](const QKeyEvent* event) {
            unused.append(QKeySequence(event->keyCombination()).toString());
          });
  QTest::keyClick(edit, Qt::Key_X);
  QTest::keyClick(edit, Qt::Key_F5);
  QTest::keyClick(edit, Qt::Key_Up);
  QVERIFY(unused.contains(QStringLiteral("F5")));
  QVERIFY(unused.contains(QStringLiteral("Up")));
  QVERIFY(!unused.contains(QStringLiteral("X")));

  QGuiApplication::clipboard()->setText(QStringLiteral("yz"));
  QTest::keyClick(edit, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
  QCOMPARE(edit->text(), QStringLiteral("xyz"));
  // The parent types every key that it gets.
  QVERIFY(terminal.text().isEmpty());
}

void TerminalTest::startsSearch() {
  // Qt Test handles this signal, but Ghostty has to ignore it when a program
  // ends.
  std::signal(SIGPIPE, SIG_IGN);
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(
      &ghostty, nullptr,
      {.command = QStringLiteral("sh -c 'echo haystack needle; cat'"),
       .waitAfterCommand = true});
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  QTRY_VERIFY(qhostty::viewportText(terminal->surface())
                  .contains(QStringLiteral("needle")));

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_START_SEARCH;
  action.action.start_search.needle = "needle";
  QVERIFY(terminal->handleAction(action).value_or(false));
  const auto* search = terminal->findChild<SearchBar*>();
  const auto* count = search->findChild<QLabel*>();
  QTRY_VERIFY(count->text().endsWith(QStringLiteral("/1")));

  // Unused keys do not reach the program.
  auto* edit = search->findChild<QLineEdit*>();
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Up, Qt::ShiftModifier, 111, 0, 0);
  QCoreApplication::sendEvent(edit, &press);
  QKeyEvent end(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier, 40, 0, 0,
                QStringLiteral("\x04"));
  QCoreApplication::sendEvent(edit, &end);
  QTest::qWait(300);
  QVERIFY(terminal->surface() != nullptr);
  QVERIFY(!ghostty_surface_process_exited(terminal->surface()));
  QVERIFY(!qhostty::viewportText(terminal->surface()).contains(u'^'));

  action = {};
  action.tag = GHOSTTY_ACTION_END_SEARCH;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCoreApplication::sendEvent(terminal, &end);
  QTRY_VERIFY(ghostty_surface_process_exited(terminal->surface()));
}

void TerminalTest::keepsExitStatus() {
  QWidget terminal;
  TerminalOverlays overlays(&terminal);
  auto* status = terminal.findChild<QLabel*>(QStringLiteral("qhostty-status"));
  overlays.setExitCode(3);
  QVERIFY(status->text().contains(u'3'));
  // The renderer reports its health at any time.
  overlays.setRendererFailed(true);
  QVERIFY(!status->text().contains(u'3'));
  auto* restart =
      terminal.findChild<QPushButton*>(QStringLiteral("qhostty-restart"));
  overlays.setRendererFailed(false);
  QVERIFY(status->isVisibleTo(&terminal));
  QVERIFY(status->text().contains(u'3'));
  QVERIFY(restart->isVisibleTo(&terminal));
  overlays.setExitCode(std::nullopt);
  QVERIFY(!status->isVisibleTo(&terminal));
}

void TerminalTest::restartsAfterExit() {
  // QtTest replaces the handler that Ghostty needs.
  std::signal(SIGPIPE, SIG_IGN);
  // On a slow computer, Ghostty would close the terminal.
  const ConfigHome home(
      "command = sh -c 'exit 3'\nwait-after-command = true\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  auto* restart =
      terminal->findChild<QPushButton*>(QStringLiteral("qhostty-restart"));
  QTRY_VERIFY(restart->isVisible());
  QSignalSpy closing(terminal, &TerminalWidget::surfaceClosing);
  restart->click();
  QTRY_COMPARE(closing.size(), 1);
  QVERIFY(terminal->surface() != nullptr);
  // The command fails again.
  QTRY_VERIFY(restart->isVisible());
}

void TerminalTest::scalesScrolling() {
  // One wheel notch is one tick, and a touchpad has a pixel delta.
  GhosttyScroll scroll = ghosttyScroll({}, {0, 120}, 1.0);
  QVERIFY(!scroll.precise);
  QCOMPARE(scroll.delta, QPointF(0, 1));
  scroll = ghosttyScroll({}, {0, -60}, 2.0);
  QCOMPARE(scroll.delta, QPointF(0, -1));

  scroll = ghosttyScroll({1, -3}, {12, -36}, 1.0);
  QVERIFY(scroll.precise);
  QCOMPARE(scroll.delta, QPointF(10, -30));
  scroll = ghosttyScroll({0, 2}, {0, 24}, 1.5);
  QCOMPARE(scroll.delta, QPointF(0, 30));
}

void TerminalTest::zoomsWithCtrlWheel() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto cellHeight = [terminal]() {
    return ghostty_surface_size(terminal->surface()).cell_height_px;
  };
  const auto turn = [terminal](int angle) {
    QWheelEvent event(QPointF(10, 10), QPointF(10, 10), QPoint(),
                      QPoint(0, angle), Qt::NoButton, Qt::ControlModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(terminal, &event);
  };
  const auto before = cellHeight();
  turn(60);
  QCOMPARE(cellHeight(), before);
  turn(60);
  turn(480);
  QTRY_VERIFY(cellHeight() > before);
  turn(-600);
  QTRY_COMPARE(cellHeight(), before);
}

void TerminalTest::hintsToInputMethods() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  QInputMethodQueryEvent query(Qt::ImHints);
  QVERIFY(QCoreApplication::sendEvent(window.currentTab()->activeTerminal(),
                                      &query));
  const auto hints =
      Qt::InputMethodHints::fromInt(query.value(Qt::ImHints).toInt());
  QVERIFY(hints.testFlag(Qt::ImhNoPredictiveText));
  QVERIFY(hints.testFlag(Qt::ImhNoAutoUppercase));
}

void TerminalTest::typesInputMethodText() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto screen = [terminal] {
    return qhostty::viewportText(terminal->surface());
  };
  // With bracketed paste on, cat shows the marks around pasted text.
  terminal->writeInput(
      QStringLiteral("printf '\\033[?2004hready\\n'; cat -v\r"));
  QTRY_VERIFY_WITH_TIMEOUT(screen().contains(QStringLiteral("\nready")), 10000);

  const QString text = QStringLiteral("\u4f60\u597d");
  QInputMethodEvent preedit(text, {});
  QApplication::sendEvent(terminal, &preedit);
  QInputMethodEvent commit;
  commit.setCommitString(text);
  QApplication::sendEvent(terminal, &commit);
  QTRY_VERIFY(screen().contains(text));
  QVERIFY(!screen().contains(QStringLiteral("200~")));

  ghostty_surface_text(terminal->surface(), "x", 1);
  QTRY_VERIFY(screen().contains(QStringLiteral("200~x")));
}

void TerminalTest::keepsTabAsTerminalInput() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  QVERIFY(terminal != nullptr);
  terminal->setFocus();
  QTRY_VERIFY(terminal->hasFocus());
  QTest::keyClick(terminal, Qt::Key_Tab);
  QCOMPARE(QApplication::focusWidget(), terminal);
}

void TerminalTest::recognizesTouchGestures() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.resize(600, 500);
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto* input = terminal->findChild<TouchInput*>();
  QSignalSpy taps(input, &TouchInput::tapped);
  QSignalSpy longPresses(input, &TouchInput::longPressed);
  QSignalSpy scrolls(input, &TouchInput::scrolled);
  QSignalSpy zooms(input, &TouchInput::zoomed);
  QPointingDevice* device = QTest::createTouchDevice();
  const auto touch = [&] { return QTest::touchEvent(terminal, device); };

  touch().press(0, {100, 100}, terminal);
  touch().release(0, {100, 100}, terminal);
  QCOMPARE(taps.size(), 1);

  touch().press(0, {100, 100}, terminal);
  touch().move(0, {100, 160}, terminal);
  touch().move(0, {100, 170}, terminal);
  touch().release(0, {100, 170}, terminal);
  QCOMPARE(scrolls.size(), 2);
  QCOMPARE(scrolls.at(0).at(1).toPointF(), QPointF(0, 60));
  QCOMPARE(scrolls.at(1).at(1).toPointF(), QPointF(0, 10));

  touch().press(0, {100, 100}, terminal);
  touch().stationary(0).press(1, {200, 100}, terminal);
  touch().stationary(0).move(1, {225, 100}, terminal);
  touch().stationary(0).move(1, {180, 100}, terminal);
  touch().release(0, {100, 100}, terminal).release(1, {180, 100}, terminal);
  QCOMPARE(zooms.size(), 2);
  QVERIFY(zooms.at(0).at(0).toInt() > 0);
  QVERIFY(zooms.at(1).at(0).toInt() < 0);
  QCOMPARE(taps.size(), 1);
  QCOMPARE(scrolls.size(), 2);

  touch().press(0, {100, 100}, terminal);
  QTRY_COMPARE(longPresses.size(), 1);
  touch().release(0, {100, 100}, terminal);
  QCOMPARE(taps.size(), 1);
  terminal->findChild<QMenu*>()->close();
}

void TerminalTest::exportsOutput() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  // The marks of the shell integration for two commands and a new prompt.
  const QString command = QStringLiteral(
      R"(printf '\033]133;A\007$ \033]133;B\007one\n\033]133;C\007first\n\033]133;D\007\033]133;A\007$ \033]133;B\007two\n\033]133;C\007\033[31mlast <1>\033[0m\nline\n\033]133;D\007\033]133;A\007$ \033]133;B\007'; exec sleep 60)");
  MainWindow window(&ghostty, nullptr, {.command = command});
  window.show();
  const ghostty_surface_t surface =
      window.currentTab()->activeTerminal()->surface();
  if (surface == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  QTRY_COMPARE(qhostty::exportText(surface, GHOSTTY_EXPORT_LAST_OUTPUT,
                                   GHOSTTY_EXPORT_PLAIN),
               QByteArray("last <1>\nline"));
  const QByteArray all =
      qhostty::exportText(surface, GHOSTTY_EXPORT_SCREEN, GHOSTTY_EXPORT_PLAIN);
  QVERIFY(all.startsWith("$ one\nfirst\n$ two\nlast <1>\nline"));
  QVERIFY(
      qhostty::exportText(surface, GHOSTTY_EXPORT_SCREEN, GHOSTTY_EXPORT_HTML)
          .contains("last &lt;1&gt;"));
  QVERIFY(qhostty::exportText(surface, GHOSTTY_EXPORT_SELECTION,
                              GHOSTTY_EXPORT_PLAIN)
              .isEmpty());
}

void TerminalTest::listsLinks() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  QTemporaryDir directory;
  QFile file(directory.filePath(QStringLiteral("notes.txt")));
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.close();
  // The second address continues on the next row.
  const QString command = QStringLiteral(
      R"(printf 'https://a.example/1 ./notes.txt ./missing.txt\n\033]8;;https://b.example/2\033\\label\033]8;;\033\\\nhttps://a.example/1\nhttps://c.example/%0300d' 0; exec sleep 60)");
  MainWindow window(&ghostty, nullptr,
                    {.directory = directory.path(), .command = command});
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const QStringList expected{
      QStringLiteral("https://c.example/") + QString(300, u'0'),
      QStringLiteral("https://a.example/1"),
      QStringLiteral("https://b.example/2"), QStringLiteral("./notes.txt")};
  QTRY_COMPARE(qhostty::viewportLinks(terminal->surface(), directory.path()),
               expected);

  TextPicker picker(terminal, &window);
  auto* list = picker.findChild<QTreeWidget*>();
  QCOMPARE(list->topLevelItemCount(), 4);
  auto* search = picker.findChild<QLineEdit*>();
  search->setText(QStringLiteral("B.example"));
  QCOMPARE(list->topLevelItemCount(), 1);
  picker.setAttribute(Qt::WA_DeleteOnClose, false);
  QTest::keyClick(search, Qt::Key_C, Qt::ControlModifier);
  QCOMPARE(QGuiApplication::clipboard()->text(),
           QStringLiteral("https://b.example/2"));
}

void TerminalTest::listsTexts() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  QTemporaryDir directory;
  QVERIFY(QDir(directory.path()).mkdir(QStringLiteral("plain name")));
  QVERIFY(QDir(directory.path()).mkdir(QStringLiteral("src")));
  const QString command = QStringLiteral(
      R"(printf 'commit 1a2b3c4d5e defaced 12345678 v1.2\nsrc: AB-12 AB-13\n10.0.0.1:80 300.1.1.1 fe80::1 12:30:45 std::b1\n'; exec cat)");
  MainWindow window(&ghostty, nullptr,
                    {.directory = directory.path(), .command = command});
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto texts = [&](const QList<qhostty::TextPattern>& patterns) {
    QStringList result;
    for (const qhostty::ScreenText& text : qhostty::screenTexts(
             terminal->surface(), directory.path(), patterns)) {
      result.append(text.text);
    }
    return result;
  };
  const QStringList expected{
      QStringLiteral("src"), QStringLiteral("1a2b3c4d5e"),
      QStringLiteral("fe80::1"), QStringLiteral("10.0.0.1")};
  QTRY_COMPARE(texts({}), expected);
  // An expression that is not valid finds nothing.
  QCOMPARE(
      texts({{QStringLiteral("Broken"), QStringLiteral("(")},
             {QStringLiteral("Ticket"), QStringLiteral(R"(AB-(\d+))")}}),
      QStringList({QStringLiteral("13"), QStringLiteral("12")}) + expected);

  // Enter inserts a text that cannot open.
  TextPicker picker(terminal, &window);
  picker.setAttribute(Qt::WA_DeleteOnClose, false);
  auto* search = picker.findChild<QLineEdit*>();
  search->setText(QStringLiteral("fe80"));
  QTest::keyClick(search, Qt::Key_Return);
  QTRY_COMPARE(qhostty::viewportText(terminal->surface())
                   .count(QStringLiteral("fe80::1")),
               2);
}

QHOSTTY_TEST_MAIN(TerminalTest)
#include "tst_Terminal.moc"
