#include "ClipboardPreview.h"
#include "GhosttyApp.h"
#include "InputCoordinates.h"
#include "InspectorWindow.h"
#include "MainWindow.h"
#include "SearchBar.h"
#include "TerminalOverlays.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TestSupport.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProgressBar>
#include <QScrollBar>
#include <QWheelEvent>
#include <QtTest>

#include <cstring>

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
  void searches();
  void keepsExitStatus();
  void scalesScrolling();
  void zoomsWithCtrlWheel();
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

  auto* contextMenu = terminal->findChild<QMenu*>(
      QStringLiteral("qhostty-context-menu"), Qt::FindDirectChildrenOnly);
  QVERIFY(contextMenu != nullptr);
  QCOMPARE(
      bindingActions(contextMenu),
      QStringList(
          {QStringLiteral("copy_to_clipboard"),
           QStringLiteral("paste_from_clipboard"),
           QStringLiteral("clear_screen"), QStringLiteral("reset"),
           QStringLiteral("prompt_surface_title"),
           QStringLiteral("new_split:up"), QStringLiteral("new_split:down"),
           QStringLiteral("new_split:left"), QStringLiteral("new_split:right"),
           QStringLiteral("new_split:auto"), QStringLiteral("close_surface"),
           QStringLiteral("prompt_tab_title"), QStringLiteral("new_tab"),
           QStringLiteral("close_tab"), QStringLiteral("toggle_tab_overview"),
           QStringLiteral("new_window"), QStringLiteral("close_window"),
           QStringLiteral("open_config"), QStringLiteral("reload_config")}));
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

  action = {};
  action.tag = GHOSTTY_ACTION_MOUSE_SHAPE;
  action.action.mouse_shape = GHOSTTY_MOUSE_SHAPE_TEXT;
  QVERIFY(terminal->handleAction(action).value_or(false));
  // Cursor changes apply once per event loop pass, as the last one wins.
  action.action.mouse_shape = GHOSTTY_MOUSE_SHAPE_POINTER;
  QVERIFY(terminal->handleAction(action).value_or(false));
  action.action.mouse_shape = GHOSTTY_MOUSE_SHAPE_TEXT;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::IBeamCursor);

  action = {};
  action.tag = GHOSTTY_ACTION_MOUSE_VISIBILITY;
  action.action.mouse_visibility = GHOSTTY_MOUSE_HIDDEN;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::BlankCursor);

  action = {};
  action.tag = GHOSTTY_ACTION_MOUSE_SHAPE;
  action.action.mouse_shape = GHOSTTY_MOUSE_SHAPE_POINTER;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::BlankCursor);

  action = {};
  action.tag = GHOSTTY_ACTION_MOUSE_VISIBILITY;
  action.action.mouse_visibility = GHOSTTY_MOUSE_VISIBLE;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCoreApplication::processEvents();
  QCOMPARE(terminal->cursor().shape(), Qt::PointingHandCursor);

  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_TAB;
  QVERIFY(!terminal->handleAction(action).has_value());
}

void TerminalTest::searches() {
  SearchBar search;
  QSignalSpy next(&search, &SearchBar::nextRequested);
  QSignalSpy previous(&search, &SearchBar::previousRequested);
  QSignalSpy closed(&search, &SearchBar::closeRequested);
  QSignalSpy changed(&search, &SearchBar::needleChanged);
  search.open(QStringLiteral("needle"));
  // Ghostty already knows this text.
  QCOMPARE(changed.size(), 0);
  auto* edit = search.findChild<QLineEdit*>();
  auto* count = search.findChild<QLabel*>();
  QCOMPARE(edit->text(), QStringLiteral("needle"));

  search.setTotal(3);
  QCOMPARE(count->text(), QStringLiteral("–/3"));
  // Ghostty counts from 0.
  search.setSelected(0);
  QCOMPARE(count->text(), QStringLiteral("1/3"));
  search.open({});
  QCOMPARE(edit->text(), QStringLiteral("needle"));
  QVERIFY(count->text().isEmpty());

  QTest::keyClick(edit, Qt::Key_Return);
  QTest::keyClick(edit, Qt::Key_Return, Qt::ShiftModifier);
  QTest::keyClick(edit, Qt::Key_Escape);
  QCOMPARE(next.size(), 1);
  QCOMPARE(previous.size(), 1);
  QCOMPARE(closed.size(), 1);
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
  overlays.setRendererFailed(false);
  QVERIFY(!status->isHidden());
  QVERIFY(status->text().contains(u'3'));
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

QHOSTTY_TEST_MAIN(TerminalTest)
#include "tst_Terminal.moc"
