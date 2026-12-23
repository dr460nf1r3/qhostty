#include "CommandPalette.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "TabColors.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TestSupport.h"

#include <QApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <optional>

class WindowActionsTest final : public QObject {
  Q_OBJECT

 private slots:
  void opensForwardedTabsAndWindows();
  void splitsSpaceEvenly();
  void routesWindowActions();
  void routesTabAndSplitActions();
  void endsZoomOnNavigation();
  void keepsZoomOnNavigationWhenConfigured();
  void movesSplitToNewTab();
  void restoresWindows();
};

void WindowActionsTest::opensForwardedTabsAndWindows() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const QString directory = QDir::currentPath();

  MainWindow* first = ghostty.activate(
      {QStringLiteral("qhostty"), QStringLiteral("+new-window")}, directory);
  QVERIFY(first != nullptr);
  auto* tabBar = first->findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QCOMPARE(tabBar->count(), 1);

  MainWindow* tabbed =
      ghostty.activate({QStringLiteral("qhostty"), QStringLiteral("+new-tab"),
                        QStringLiteral("--title=Logs")},
                       directory);
  QCOMPARE(tabbed, first);
  QCOMPARE(tabBar->count(), 2);
  QCOMPARE(first->currentTab()->title(), QStringLiteral("Logs"));

  MainWindow* second = ghostty.activate(
      {QStringLiteral("qhostty"), QStringLiteral("+new-window")}, directory);
  QVERIFY(second != first);
  delete second;
  delete first;
}

void WindowActionsTest::splitsSpaceEvenly() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.resize(1001, 600);
  window.show();
  TerminalTab* tab = window.currentTab();
  TerminalWidget* source = tab->activeTerminal();
  QTRY_VERIFY(source->width() > 900);
  const int total = source->width();

  TerminalWidget* second = tab->newSplit(source, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  QVERIFY(second != nullptr);
  auto* splitter = qobject_cast<QSplitter*>(source->parentWidget());
  QVERIFY(splitter != nullptr);
  QTRY_VERIFY(std::abs(source->width() - second->width()) <= 2);
  QTRY_VERIFY(source->width() + second->width() >= total - 2);

  const int half = second->width();
  TerminalWidget* third = tab->newSplit(second, GHOSTTY_SPLIT_DIRECTION_LEFT);
  QVERIFY(third != nullptr);
  QCOMPARE(third->parentWidget(), splitter);
  QTRY_VERIFY(std::abs(second->width() - third->width()) <= 2);
  QVERIFY(std::abs(source->width() - half) <= 2);
}

void WindowActionsTest::routesWindowActions() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalWidget* source = window.currentTab()->activeTerminal();
  QVERIFY(source != nullptr);
  const QString tabTitle = window.windowTitle();

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_SET_WINDOW_TITLE;
  action.action.set_title.title = "Build";
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(window.windowTitle(), QStringLiteral("Build"));
  action.action.set_title.title = "";
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(window.windowTitle(), tabTitle);

  action = {};
  action.tag = GHOSTTY_ACTION_RESIZE_WINDOW;
  action.action.resize_window = {0, 0};
  QVERIFY(window.handleAction(source, action).value_or(false));

  window.addTab();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QVERIFY(tabBar != nullptr);
  QCOMPARE(tabBar->count(), 2);
  action = {};
  action.tag = GHOSTTY_ACTION_MOVE_TAB_TO_NEW_WINDOW;
  QVERIFY(window.handleAction(window.currentTab()->activeTerminal(), action)
              .value_or(false));
  QCOMPARE(tabBar->count(), 1);
  QList<QPointer<MainWindow>> detached;
  for (QWidget* widget : QApplication::topLevelWidgets()) {
    auto* other = qobject_cast<MainWindow*>(widget);
    if (other != nullptr && other != &window) {
      detached.append(other);
    }
  }
  QCOMPARE(detached.size(), 1);
  qDeleteAll(detached);
}

void WindowActionsTest::routesTabAndSplitActions() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());

  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  auto* stack = window.findChild<QStackedWidget*>();
  QVERIFY(tabBar != nullptr);
  QVERIFY(stack != nullptr);
  QCOMPARE(tabBar->count(), 1);

  TerminalTab* firstTab = window.currentTab();
  QVERIFY(firstTab != nullptr);
  TerminalWidget* source = firstTab->activeTerminal();
  QVERIFY(source != nullptr);

  CommandPalette palette(source->config(), source, {source});
  QVERIFY(palette.entryCount() >= 1);

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_FLOAT_WINDOW;
  action.action.float_window = GHOSTTY_FLOAT_WINDOW_ON;
  QVERIFY(window.handleAction(source, action).value_or(false));
  QVERIFY(window.isHidden());

  action = {};
  action.tag = GHOSTTY_ACTION_NEW_TAB;
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(tabBar->count(), 2);

  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_TAB;
  action.action.goto_tab = static_cast<ghostty_action_goto_tab_e>(1);
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(tabBar->currentIndex(), 0);

  action.action.goto_tab = static_cast<ghostty_action_goto_tab_e>(9);
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(tabBar->currentIndex(), 1);

  const std::optional<bool> tabNoOp = window.handleAction(source, action);
  QVERIFY(tabNoOp.has_value());
  QVERIFY(!tabNoOp.value());

  action = {};
  action.tag = GHOSTTY_ACTION_NEW_SPLIT;
  action.action.new_split = GHOSTTY_SPLIT_DIRECTION_RIGHT;
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(firstTab->terminals().size(), 2);

  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_SPLIT;
  action.action.goto_split = GHOSTTY_GOTO_SPLIT_NEXT;
  QVERIFY(window.handleAction(source, action).value_or(false));

  action = {};
  action.tag = GHOSTTY_ACTION_RESIZE_SPLIT;
  action.action.resize_split = {10, GHOSTTY_RESIZE_SPLIT_RIGHT};
  QVERIFY(window.handleAction(source, action).value_or(false));

  action = {};
  action.tag = GHOSTTY_ACTION_EQUALIZE_SPLITS;
  QVERIFY(window.handleAction(source, action).value_or(false));

  action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM;
  QVERIFY(window.handleAction(source, action).value_or(false));
  QVERIFY(window.handleAction(source, action).value_or(false));

  action = {};
  action.tag = GHOSTTY_ACTION_MOVE_TAB;
  action.action.move_tab.amount = 1;
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(stack->indexOf(firstTab), 1);
  QCOMPARE(tabBar->count(), 2);

  action = {};
  action.tag = GHOSTTY_ACTION_RENDER;
  QVERIFY(!window.handleAction(source, action).has_value());
}

void WindowActionsTest::endsZoomOnNavigation() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_NEW_SPLIT;
  action.action.new_split = GHOSTTY_SPLIT_DIRECTION_RIGHT;
  QVERIFY(window.handleAction(first, action).value_or(false));
  TerminalWidget* second = tab->activeTerminal();
  QVERIFY(second != first);

  action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM;
  QVERIFY(window.handleAction(second, action).value_or(false));
  QVERIFY(first->isHidden());

  // Without split-preserve-zoom = navigation, moving to another split ends
  // the zoom, as in Ghostty.
  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_SPLIT;
  action.action.goto_split = GHOSTTY_GOTO_SPLIT_PREVIOUS;
  QVERIFY(window.handleAction(second, action).value_or(false));
  QCOMPARE(tab->activeTerminal(), first);
  QVERIFY(!first->isHidden());
  QVERIFY(!second->isHidden());
}

void WindowActionsTest::keepsZoomOnNavigationWhenConfigured() {
  const ConfigHome config("split-preserve-zoom = navigation\n");
  QVERIFY(config.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_NEW_SPLIT;
  action.action.new_split = GHOSTTY_SPLIT_DIRECTION_RIGHT;
  QVERIFY(window.handleAction(first, action).value_or(false));
  TerminalWidget* second = tab->activeTerminal();

  action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM;
  QVERIFY(window.handleAction(second, action).value_or(false));

  // The zoom moves to the split that gets focus.
  action = {};
  action.tag = GHOSTTY_ACTION_GOTO_SPLIT;
  action.action.goto_split = GHOSTTY_GOTO_SPLIT_PREVIOUS;
  QVERIFY(window.handleAction(second, action).value_or(false));
  QCOMPARE(tab->activeTerminal(), first);
  QVERIFY(!first->isHidden());
  QVERIFY(second->isHidden());
}

void WindowActionsTest::movesSplitToNewTab() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();

  // The only terminal of a tab stays.
  emit first->newTabRequested();
  QCOMPARE(tabBar->count(), 1);

  TerminalWidget* second = tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  emit second->newTabRequested();
  QCOMPARE(tabBar->count(), 2);
  QCOMPARE(tab->terminals(), QList<TerminalWidget*>{first});
  QVERIFY(window.currentTab() != tab);
  QCOMPARE(window.currentTab()->terminals(), QList<TerminalWidget*>{second});

  // The new tab handles the terminal, and the old one does not.
  second->setTitle(QStringLiteral("moved"));
  QCOMPARE(tabBar->tabText(1), QStringLiteral("moved"));
  QVERIFY(tabBar->tabText(0) != QStringLiteral("moved"));
}

void WindowActionsTest::restoresWindows() {
  QTemporaryDir directory;
  const QByteArray path = directory.path().toUtf8();
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  QJsonObject state;
  {
    MainWindow window(&ghostty);
    window.resize(700, 500);
    ghostty_surface_config_s config = ghostty_surface_config_new();
    config.working_directory = path.constData();
    window.addTab(&config);
    TerminalTab* tab = window.currentTab();
    TerminalWidget* first = tab->activeTerminal();
    tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_RIGHT);
    tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_DOWN);
    tab->present(first);
    tab->setTitleOverride(QStringLiteral("work"));
    tab->setColorRole(qhostty::TabColorRole::Link);
    window.addTab();
    window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"))
        ->setCurrentIndex(1);
    state = window.saveState();
  }
  QVERIFY(MainWindow::hasTabs(state));
  QVERIFY(!MainWindow::hasTabs({}));

  MainWindow window(&ghostty, nullptr, nullptr, false);
  window.restoreState(
      QJsonDocument::fromJson(QJsonDocument(state).toJson()).object());
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QCOMPARE(window.size(), QSize(700, 500));
  QCOMPARE(tabBar->count(), 3);
  QCOMPARE(tabBar->currentIndex(), 1);
  QCOMPARE(tabBar->tabText(1), QStringLiteral("work"));

  TerminalTab* tab = window.currentTab();
  QCOMPARE(tab->colorRole(), qhostty::TabColorRole::Link);
  QCOMPARE(tab->terminals().size(), 3);
  QCOMPARE(tab->activeTerminal()->workingDirectory(), directory.path());
  auto* outer = tab->findChild<QSplitter*>({}, Qt::FindDirectChildrenOnly);
  QVERIFY(outer != nullptr);
  QCOMPARE(outer->orientation(), Qt::Horizontal);
  QCOMPARE(outer->count(), 2);
  auto* inner = qobject_cast<QSplitter*>(outer->widget(0));
  QVERIFY(inner != nullptr);
  QCOMPARE(inner->orientation(), Qt::Vertical);
  QCOMPARE(inner->widget(0), tab->activeTerminal());
}

QHOSTTY_TEST_MAIN(WindowActionsTest)
#include "tst_WindowActions.moc"
