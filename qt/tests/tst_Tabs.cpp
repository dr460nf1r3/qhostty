#include "EmbeddedTabs.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "PresetDialog.h"
#include "Presets.h"
#include "TabColors.h"
#include "TabOverview.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TestSupport.h"

#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <QtTest>

#include <optional>

class TabsTest final : public QObject {
  Q_OBJECT

 private slots:
  void controlsTabBarVisibility();
  void colorsTabs();
  void showsTabOverview();
  void handlesTabBarClicks();
  void stylesTabBar();
  void colorsTabsWithOutputAlerts();
  void switchesTabsByHorizontalScroll();
  void insertsNewTabs();
  void focusesTabAfterClose();
  void switchesTabsInLastUsedOrder();
  void embedsTabs();
  void opensPresets();
};

void TabsTest::controlsTabBarVisibility() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QVERIFY(tabBar != nullptr);

  ghostty_config_t config = configFromText("window-show-tab-bar = auto\n");
  QVERIFY(config != nullptr);
  window.applyConfig(config);
  ghostty_config_free(config);
  QVERIFY(tabBar->isHidden());

  window.addTab();
  QVERIFY(!tabBar->isHidden());

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_CLOSE_TAB;
  QVERIFY(window.handleAction(window.currentTab()->activeTerminal(), action)
              .value_or(false));
  QCOMPARE(tabBar->count(), 1);
  QVERIFY(tabBar->isHidden());

  config = configFromText("window-show-tab-bar = always\n");
  QVERIFY(config != nullptr);
  action = {};
  action.tag = GHOSTTY_ACTION_CONFIG_CHANGE;
  action.action.config_change.config = config;
  QVERIFY(window.currentTab()->activeTerminal()->handleAction(action).value_or(
      false));
  ghostty_config_free(config);
  QVERIFY(!tabBar->isHidden());

  window.addTab();
  QCOMPARE(tabBar->count(), 2);
  config = configFromText("window-show-tab-bar = never\n");
  QVERIFY(config != nullptr);
  action.action.config_change.config = config;
  QVERIFY(window.currentTab()->activeTerminal()->handleAction(action).value_or(
      false));
  ghostty_config_free(config);
  QVERIFY(tabBar->isHidden());
}

void TabsTest::colorsTabs() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* tab = window.currentTab();
  QVERIFY(tabBar->tabIcon(0).isNull());

  // The colors are roles of the color scheme.
  QVERIFY(!qhostty::tabColorRoles().isEmpty());
  for (const qhostty::TabColorRole role : qhostty::tabColorRoles()) {
    const QString id = qhostty::tabColorId(role);
    QVERIFY2(qhostty::tabColor(role).isValid(), qPrintable(id));
    QCOMPARE(qhostty::tabColorRoleFromId(id), role);
  }
  tab->setColorRole(qhostty::TabColorRole::Link);
  QVERIFY(!tabBar->tabIcon(0).isNull());
  tab->setColorRole(qhostty::TabColorRole::None);
  QVERIFY(tabBar->tabIcon(0).isNull());
}

void TabsTest::showsTabOverview() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.addTab();
  window.addTab();
  window.show();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  for (int index = 0; index < 3; ++index) {
    tabBar->setTabText(index, QStringLiteral("tab %1").arg(index));
  }
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_TAB_OVERVIEW;
  const auto toggle = [&]() {
    static_cast<void>(
        window.handleAction(window.currentTab()->activeTerminal(), action));
    return window.findChild<TabOverview*>();
  };

  QPointer<TabOverview> overview = toggle();
  QVERIFY(overview != nullptr);
  auto* list = overview->findChild<QListWidget*>();
  auto* search = overview->findChild<QLineEdit*>();
  QCOMPARE(list->count(), 3);
  QCOMPARE(list->currentRow(), 2);
  search->setText(QStringLiteral("TAB 1"));
  QCOMPARE(list->currentRow(), 1);
  QVERIFY(list->item(0)->isHidden());
  QTest::keyClick(search, Qt::Key_Return);
  QCOMPARE(tabBar->currentIndex(), 1);
  QTRY_VERIFY(overview == nullptr);

  // Escape and the action close it without a change.
  overview = toggle();
  search = overview->findChild<QLineEdit*>();
  QTest::keyClick(search, Qt::Key_Left);
  QTest::keyClick(search, Qt::Key_Escape);
  QTRY_VERIFY(overview == nullptr);
  overview = toggle();
  toggle();
  QTRY_VERIFY(overview == nullptr);
  QCOMPARE(tabBar->currentIndex(), 1);
}

void TabsTest::handlesTabBarClicks() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  ghostty_config_t config = configFromText("gtk-wide-tabs = false\n");
  MainWindow window(&ghostty);
  window.applyConfig(config);
  ghostty_config_free(config);
  window.addTab();
  window.addTab();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QCOMPARE(tabBar->count(), 3);

  // Press on one tab and release on another: nothing.
  QTest::mousePress(tabBar, Qt::MiddleButton, {}, tabBar->tabRect(0).center());
  QTest::mouseRelease(tabBar, Qt::MiddleButton, {},
                      tabBar->tabRect(1).center());
  QCOMPARE(tabBar->count(), 3);
  QTest::mouseClick(tabBar, Qt::MiddleButton, {}, tabBar->tabRect(1).center());
  QCOMPARE(tabBar->count(), 2);

  // Without a surface, closing a tab asks nothing.
  window.show();
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const QPoint empty(tabBar->width() - 5, tabBar->height() / 2);
  QVERIFY(tabBar->tabAt(empty) < 0);
  QTest::mouseDClick(tabBar, Qt::LeftButton, {}, empty);
  QCOMPARE(tabBar->count(), 3);
}

void TabsTest::stylesTabBar() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  const auto apply = [&window](const QByteArray& text) {
    ghostty_config_t config = configFromText(text);
    window.applyConfig(config);
    ghostty_config_free(config);
  };

  apply(
      "window-theme = ghostty\nbackground = #102030\nforeground = #f0e0d0\n"
      "window-title-font-family = Some Font\n");
  QCOMPARE(tabBar->palette().color(QPalette::Window), QColor(0x10, 0x20, 0x30));
  QCOMPARE(tabBar->palette().color(QPalette::WindowText),
           QColor(0xf0, 0xe0, 0xd0));
  QCOMPARE(tabBar->font().family(), QStringLiteral("Some Font"));

  apply(
      "window-theme = ghostty\nbackground = #102030\n"
      "window-titlebar-background = #405060\n");
  QCOMPARE(tabBar->palette().color(QPalette::Window), QColor(0x40, 0x50, 0x60));

  apply("background = #102030\n");
  QCOMPARE(tabBar->palette().color(QPalette::Window),
           window.palette().color(QPalette::Window));
  QCOMPARE(tabBar->font().family(), window.font().family());
}

void TabsTest::colorsTabsWithOutputAlerts() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* first = window.currentTab();
  window.addTab();
  QCOMPARE(tabBar->currentIndex(), 1);

  QVERIFY(qhostty::tabAlertColor().isValid());
  emit first->activeTerminal()->outputAlerted();
  QCOMPARE(tabBar->tabTextColor(0), qhostty::tabAlertColor());
  emit window.currentTab()->activeTerminal()->outputAlerted();
  QVERIFY(!tabBar->tabTextColor(1).isValid());

  tabBar->setCurrentIndex(0);
  QVERIFY(!tabBar->tabTextColor(0).isValid());
}

void TabsTest::switchesTabsByHorizontalScroll() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  window.addTab();
  window.addTab();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  if (QGuiApplication::platformName() == QStringLiteral("xcb")) {
    QSKIP("X11 has no pixel distances");
  }
  const auto scroll = [&window](QPoint pixels) {
    QWheelEvent event(QPointF(10, 10), QPointF(10, 10), pixels, pixels * 12,
                      Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
    QCoreApplication::sendEvent(window.currentTab()->activeTerminal(), &event);
  };
  tabBar->setCurrentIndex(1);
  scroll({60, 0});
  QCOMPARE(tabBar->currentIndex(), 1);
  scroll({60, 0});
  QCOMPARE(tabBar->currentIndex(), 2);
  scroll({-130, 0});
  QCOMPARE(tabBar->currentIndex(), 1);
  scroll({-130, 200});
  QCOMPARE(tabBar->currentIndex(), 1);
}

void TabsTest::insertsNewTabs() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* stack = window.findChild<QStackedWidget*>();
  window.addTab();
  window.addTab();
  QCOMPARE(stack->count(), 3);

  // The default "current" puts a new tab after the selected tab.
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  tabBar->setCurrentIndex(0);
  const int current = window.addTab();
  QCOMPARE(current, 1);
  QCOMPARE(tabBar->currentIndex(), 1);
  QCOMPARE(stack->currentIndex(), 1);

  ghostty_config_t config = configFromText("window-new-tab-position = end\n");
  QVERIFY(config != nullptr);
  window.applyConfig(config);
  ghostty_config_free(config);
  tabBar->setCurrentIndex(0);
  QCOMPARE(window.addTab(), 4);
}

void TabsTest::focusesTabAfterClose() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* stack = window.findChild<QStackedWidget*>();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  const auto closeTab = [&](int index) {
    auto* tab = qobject_cast<TerminalTab*>(stack->widget(index));
    ghostty_action_s action = {};
    action.tag = GHOSTTY_ACTION_CLOSE_TAB;
    action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_THIS;
    QVERIFY(window.handleAction(tab->activeTerminal(), action).value_or(false));
  };
  window.addTab();
  window.addTab();
  window.addTab();
  QCOMPARE(stack->count(), 4);

  // The default "right" selects the tab to the right.
  tabBar->setCurrentIndex(1);
  QWidget* right = stack->widget(2);
  closeTab(1);
  QCOMPARE(stack->currentWidget(), right);
  QCOMPARE(tabBar->currentIndex(), stack->currentIndex());

  ghostty_config_t config = configFromText("window-close-tab-focus = left\n");
  QVERIFY(config != nullptr);
  window.applyConfig(config);
  ghostty_config_free(config);
  QWidget* left = stack->widget(0);
  closeTab(1);
  QCOMPARE(stack->currentWidget(), left);

  // Without a tab on the left, the tab on the right gets the focus.
  QWidget* next = stack->widget(1);
  closeTab(0);
  QCOMPARE(stack->currentWidget(), next);

  // In a right-to-left layout, left is the next index.
  window.addTab();
  window.addTab();
  window.setLayoutDirection(Qt::RightToLeft);
  tabBar->setCurrentIndex(1);
  QWidget* shownLeft = stack->widget(2);
  closeTab(1);
  QCOMPARE(stack->currentWidget(), shownLeft);
}

void TabsTest::switchesTabsInLastUsedOrder() {
  const auto restore =
      qScopeGuard([] { GhosttyApp::setLastUsedTabOrder(false); });
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  window.addTab();
  window.addTab();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto key = [&window](QEvent::Type type, int code, quint32 scanCode,
                             Qt::KeyboardModifiers modifiers) {
    QKeyEvent event(type, code, modifiers, scanCode, 0, 0);
    QCoreApplication::sendEvent(window.currentTab()->activeTerminal(), &event);
  };
  const auto ctrlTab = [&key](Qt::KeyboardModifiers extra = {}) {
    key(QEvent::KeyPress, extra ? Qt::Key_Backtab : Qt::Key_Tab, 23,
        Qt::ControlModifier | extra);
  };
  const auto releaseCtrl = [&key]() {
    key(QEvent::KeyRelease, Qt::Key_Control, 37, Qt::ControlModifier);
  };

  // Off by default: the order of the tab bar.
  QVERIFY(!GhosttyApp::lastUsedTabOrder());
  tabBar->setCurrentIndex(0);
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 1);
  releaseCtrl();

  GhosttyApp::setLastUsedTabOrder(true);
  tabBar->setCurrentIndex(2);
  tabBar->setCurrentIndex(0);  // Last used: 0, 2, 1.
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 2);
  releaseCtrl();
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 0);
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 1);
  ctrlTab(Qt::ShiftModifier);
  QCOMPARE(tabBar->currentIndex(), 0);
  releaseCtrl();
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 2);
  releaseCtrl();
}

void TabsTest::embedsTabs() {
  QTemporaryDir directory;
  QPointer<GhosttyApp> alive;
  {
    auto app =
        std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
    QVERIFY(app->initialize());
    alive = app.get();
    QMainWindow host;
    auto* tabs = new EmbeddedTabs(std::move(app));
    host.setCentralWidget(tabs);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->foregroundPid(), -1);
    QCOMPARE(tabs->shellPid(), 0);
    tabs->showShell(directory.path());
    QCOMPARE(tabs->workingDirectory(), directory.path());

    // The terminal is not in the window while the host creates the part.
    QVERIFY(tabs->findChild<TerminalWidget*>() == nullptr);
    tabs->currentWidget()->setProperty("host", 1);
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->currentWidget()->property("host").toInt(), 1);
    TerminalWidget* first = tabs->findChild<TerminalWidget*>();
    QVERIFY(first != nullptr);
    QCOMPARE(EmbeddedTabs::of(first), tabs);
    ghostty_action_s action = {};
    action.tag = GHOSTTY_ACTION_NEW_TAB;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->currentIndex(), 1);
    action.tag = GHOSTTY_ACTION_GOTO_TAB;
    action.action.goto_tab = GHOSTTY_GOTO_TAB_NEXT;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(tabs->currentIndex(), 0);
    QCOMPARE(tabs->focusProxy(), tabs->currentWidget());
    action.tag = GHOSTTY_ACTION_NEW_SPLIT;
    action.action.new_split = GHOSTTY_SPLIT_DIRECTION_RIGHT;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(tabs->currentWidget()->findChildren<TerminalWidget*>().size(), 2);

    // The terminal gets all keys, unless the host wants one.
    QKeyEvent key(QEvent::ShortcutOverride, Qt::Key_F4, Qt::NoModifier);
    key.ignore();
    QVERIFY(QCoreApplication::sendEvent(first, &key));
    QVERIFY(key.isAccepted());
    connect(tabs, &EmbeddedTabs::shortcutOverride, tabs,
            [](QKeyEvent* event, bool& override) {
              override = event->key() != Qt::Key_F4;
            });
    key.ignore();
    QCoreApplication::sendEvent(first, &key);
    QVERIFY(!key.isAccepted());

    QSignalSpy closed(tabs, &EmbeddedTabs::lastTabClosed);
    action.tag = GHOSTTY_ACTION_CLOSE_TAB;
    action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(closed.size(), 0);
    action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_THIS;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(closed.size(), 1);
  }
  QVERIFY(alive == nullptr);
}

void TabsTest::opensPresets() {
  QTemporaryDir directory;
  const QList<qhostty::Preset> presets{
      {QStringLiteral("server"), QStringLiteral("sleep 60"), directory.path(),
       qhostty::TabColorRole::Link},
      {QStringLiteral("a & b"), {}, {}, qhostty::TabColorRole::None}};
  QVERIFY(qhostty::savePresets(
      {presets.first(), presets.first(), presets.first()}));
  QVERIFY(qhostty::savePresets(presets));
  QCOMPARE(qhostty::loadPresets(), presets);

  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* menu = window.currentTab()->activeTerminal()->findChild<QMenu*>(
      QStringLiteral("qhostty-preset-menu"));
  QVERIFY(menu != nullptr);
  emit menu->aboutToShow();
  QCOMPARE(menu->actions().size(), 4);
  QCOMPARE(menu->actions().at(1)->text(), QStringLiteral("a && b"));
  menu->actions().first()->trigger();
  QCOMPARE(window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"))->count(),
           2);
  QCOMPARE(window.currentTab()->colorRole(), qhostty::TabColorRole::Link);

  // The editor adds, moves and removes presets.
  qhostty::PresetDialog dialog(presets);
  dialog.findChild<QPushButton*>(QStringLiteral("qhostty-preset-add"))->click();
  auto* name =
      dialog.findChild<QLineEdit*>(QStringLiteral("qhostty-preset-name"));
  name->setText(QStringLiteral("third"));
  QCOMPARE(dialog.presets().size(), 3);
  QCOMPARE(dialog.presets().at(2).name, QStringLiteral("third"));
  name->setText(QStringLiteral(" "));
  QCOMPARE(dialog.presets(), presets);
  dialog.findChild<QPushButton*>(QStringLiteral("qhostty-preset-up"))->click();
  name->setText(QStringLiteral("third"));
  QCOMPARE(dialog.presets().at(1).name, QStringLiteral("third"));
  QCOMPARE(dialog.presets().at(2), presets.at(1));
  dialog.findChild<QPushButton*>(QStringLiteral("qhostty-preset-remove"))
      ->click();
  QCOMPARE(dialog.presets(), presets);
  QVERIFY(qhostty::savePresets({}));
}

QHOSTTY_TEST_MAIN(TabsTest)
#include "tst_Tabs.moc"
