#include "AboutDialog.h"
#include "BindingActions.h"
#include "CloseQuestion.h"
#include "ClosedItems.h"
#include "CommandPalette.h"
#include "ConfigReader.h"
#include "GhosttyApp.h"
#include "GlobalMenu.h"
#include "MainWindow.h"
#include "Presets.h"
#include "ShortcutTranslation.h"
#include "SplitHandle.h"
#include "SplitPane.h"
#include "TabBar.h"
#include "TabColors.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TestSupport.h"
#include "UpdateCheck.h"
#include "settings/ConfigStore.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QEnterEvent>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <csignal>
#include <optional>
#include <tuple>
#include <utility>

class WindowActionsTest final : public QObject {
  Q_OBJECT

 private slots:
  static void initTestCase();
  void opensForwardedTabsAndWindows();
  void appliesOptionsToOneWindow();
  void reloadsOptionsOfWindow();
  void restoresOptionsOfWindow();
  void hidesTitleBarWhenMaximized();
  void comparesReleases_data();
  void comparesReleases();
  void checksForUpdates();
  void splitsTerminalWithId();
  void splitsSpaceEvenly();
  void routesWindowActions();
  void routesTabAndSplitActions();
  void endsZoomOnNavigation();
  void keepsZoomOnNavigationWhenConfigured();
  void movesSplitToNewTab();
  void movesSplitToNewWindow();
  void showsSplitHeaders();
  void restoresWindows();
  void closesSplitsAtOnce();
  void reopensClosedTab();
  void reopensClosedSplits();
  void reopensClosedWindow();
  void endsClosedTerminals();
  void keepsProcessOfClosedTab();
  void asksOnceForAllTabs();
  void asksAgainForNewTerminals();
  void stopsAskingBeforeClose();
  void namesRunningPrograms();
  void showsCommandPalette();
  void fillsGlobalMenu();
  void showsKeybindsInMenu();
  void listsVersions();
  void hidesQuickTerminalOnFocusLoss();
  void fadesSplitHandle();
};

void WindowActionsTest::initTestCase() {
  // Qt Test handles this signal, but Ghostty has to ignore it when a program
  // ends.
  std::signal(SIGPIPE, SIG_IGN);
}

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

  // Without an ID, the active terminal splits.
  TerminalTab* tab = first->currentTab();
  QCOMPARE(
      ghostty.activate(
          {QStringLiteral("qhostty"), QStringLiteral("+new-split"),
           QStringLiteral("--direction=left"), QStringLiteral("--command=cat")},
          directory),
      first);
  QCOMPARE(tab->terminals().size(), 2);
  QCOMPARE(tab->activeTerminal(), tab->terminals().first());
  QCOMPARE(tab->activeTerminal()->startCommand(), QStringLiteral("cat"));
  QCOMPARE(tab->activeTerminal()->workingDirectory(), directory);
  for (const char* argument : {"--surface-id=0x1", "--direction=middle"}) {
    QVERIFY(ghostty.activate(
                {QStringLiteral("qhostty"), QStringLiteral("+new-split"),
                 QString::fromLatin1(argument)},
                directory) == nullptr);
  }
  QCOMPARE(tab->terminals().size(), 2);

  MainWindow* second = ghostty.activate(
      {QStringLiteral("qhostty"), QStringLiteral("+new-window")}, directory);
  QVERIFY(second != first);
  delete second;
  delete first;
}

namespace {
QStringList newWindow(const QStringList& options) {
  return QStringList{QStringLiteral("qhostty"), QStringLiteral("+new-window")} +
         options;
}

QByteArray backgroundOf(const MainWindow* window) {
  const TerminalWidget* terminal = window->currentTab()->activeTerminal();
  return qhostty::configColor(terminal->config(), "background")
      .value_or(QColor())
      .name()
      .toLatin1();
}
}  // namespace

void WindowActionsTest::appliesOptionsToOneWindow() {
  const ConfigHome home("background = #101010\n");
  QVERIFY(home.isValid());
  QTemporaryDir directory;
  QFile file(directory.filePath(QStringLiteral("more")));
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("cursor-style = bar\n");
  file.close();

  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const MainWindow* plain = ghostty.activate(newWindow({}), directory.path());
  // The path is relative to the folder of the sender.
  MainWindow* own = ghostty.activate(
      newWindow({QStringLiteral("--background=#202020"),
                 QStringLiteral("--window-subtitle=working-directory"),
                 QStringLiteral("--config-file=more")}),
      directory.path());
  QCOMPARE(backgroundOf(plain), "#101010");
  QCOMPARE(backgroundOf(own), "#202020");
  QCOMPARE(qhostty::configText(own->config(), "cursor-style"), "bar");
  QCOMPARE(qhostty::configText(own->config(), "window-subtitle"),
           "working-directory");
  QCOMPARE(qhostty::configText(plain->config(), "window-subtitle"), "false");

  // New tabs and splits have the options of the window.
  own->addTab();
  QCOMPARE(backgroundOf(own), "#202020");
  TerminalTab* tab = own->currentTab();
  tab->newSplit(tab->activeTerminal(), GHOSTTY_SPLIT_DIRECTION_RIGHT);
  QCOMPARE(backgroundOf(own), "#202020");

  // A tab in an existing window can have other options than the window.
  MainWindow* tabbed =
      ghostty.activate({QStringLiteral("qhostty"), QStringLiteral("+new-tab"),
                        QStringLiteral("--background=#303030")},
                       directory.path());
  QCOMPARE(backgroundOf(tabbed), "#303030");
  // A split, an inherited tab, a preset and a new window keep them.
  tab = tabbed->currentTab();
  tab->newSplit(tab->activeTerminal(), GHOSTTY_SPLIT_DIRECTION_RIGHT);
  QCOMPARE(backgroundOf(tabbed), "#303030");
  emit tabbed->findChild<TabBar*>()->newTabRequested();
  QVERIFY(tabbed->currentTab() != tab);
  QCOMPARE(backgroundOf(tabbed), "#303030");
  qhostty::openPreset(tabbed, {});
  QCOMPARE(backgroundOf(tabbed), "#303030");
  if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
    TerminalWidget* source = tabbed->currentTab()->activeTerminal();
    QTRY_VERIFY(source->surface() != nullptr);
    const qsizetype windows = ghostty.windows().size();
    source->runBindingAction(QStringLiteral("new_window"));
    QTRY_COMPARE(ghostty.windows().size(), windows + 1);
    QCOMPARE(backgroundOf(ghostty.windows().constLast()), "#303030");
  }
  tabbed->addTab();
  QVERIFY(backgroundOf(tabbed) != "#303030");
}

void WindowActionsTest::reloadsOptionsOfWindow() {
  if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
    QSKIP("Terminals need an OpenGL context");
  }
  const ConfigHome home("background = #101010\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const MainWindow* plain =
      ghostty.activate(newWindow({}), QDir::currentPath());
  const MainWindow* own = ghostty.activate(
      newWindow({QStringLiteral("--background=#202020")}), QDir::currentPath());
  QTRY_VERIFY(own->currentTab()->activeTerminal()->surface() != nullptr);

  QVERIFY(home.write("background = #404040\nforeground = #505050\n"));
  QVERIFY(ghostty.reloadConfig());
  QTRY_COMPARE(backgroundOf(plain), "#404040");
  QCOMPARE(backgroundOf(own), "#202020");
  const auto foreground = [](const MainWindow* window) {
    return qhostty::configColor(
               window->currentTab()->activeTerminal()->config(), "foreground")
        ->name();
  };
  QTRY_COMPARE(foreground(own), QStringLiteral("#505050"));
}

void WindowActionsTest::restoresOptionsOfWindow() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const MainWindow* own = ghostty.activate(
      newWindow({QStringLiteral("--background=#202020")}), QDir::currentPath());
  auto* restored = new MainWindow(&ghostty, nullptr, {}, false);
  restored->restoreState(own->saveState());
  QCOMPARE(backgroundOf(restored), "#202020");
  QCOMPARE(qhostty::configColor(restored->config(), "background"),
           QColor(QStringLiteral("#202020")));
}

void WindowActionsTest::hidesTitleBarWhenMaximized() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow* window = ghostty.activate(
      newWindow({QStringLiteral("--gtk-titlebar-hide-when-maximized")}),
      QDir::currentPath());
  const auto frameless = [window] {
    return window->windowHandle()->flags().testFlag(Qt::FramelessWindowHint);
  };
  QVERIFY(!frameless());
  window->setWindowState(Qt::WindowMaximized);
  QTRY_VERIFY(frameless());
  QVERIFY(window->isVisible());
  window->setWindowState(Qt::WindowNoState);
  QTRY_VERIFY(!frameless());
}

void WindowActionsTest::comparesReleases_data() {
  QTest::addColumn<QString>("version");
  QTest::addColumn<QString>("than");
  QTest::addColumn<bool>("newer");
  const auto add = [](const char* version, const char* than, bool newer) {
    QTest::addRow("%s > %s", version, than)
        << QString::fromLatin1(version) << QString::fromLatin1(than) << newer;
  };
  add("1.4.0-qhostty6", "1.4.0-qhostty5", true);
  add("1.4.0-qhostty10", "1.4.0-qhostty9", true);
  add("1.10.0-qhostty1", "1.9.9-qhostty3", true);
  add("1.4.0-qhostty5", "1.4.0-qhostty5", false);
  add("1.4.0-qhostty5", "1.4.1-qhostty1", false);
  add("1.4.0-qhostty6", "1.4.0-qhostty5-3-gabcdef0", false);
  add("v1.4.0", "1.4.0-qhostty5", false);
}

void WindowActionsTest::comparesReleases() {
  QFETCH(const QString, version);
  QFETCH(const QString, than);
  QFETCH(const bool, newer);
  QCOMPARE(qhostty::isNewerRelease(version, than), newer);
}

void WindowActionsTest::checksForUpdates() {
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost));
  QByteArray body = R"({"tag_name": "1.4.0-qhostty6"})";
  QByteArray request;
  connect(&server, &QTcpServer::newConnection, &server, [&] {
    QTcpSocket* socket = server.nextPendingConnection();
    connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
      request = socket->readAll();
      socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
      socket->disconnectFromHost();
    });
  });
  const QUrl source(
      QStringLiteral("http://127.0.0.1:%1/latest").arg(server.serverPort()));
  // The text of the result, and whether there is a release to show.
  const auto check = [&source](const QString& version) {
    qhostty::UpdateCheck dialog(version, nullptr, source);
    dialog.show();
    auto* label = dialog.findChild<QLabel*>();
    const QString waiting = label->text();
    [&] { QTRY_VERIFY(label->text() != waiting); }();
    const QList<QPushButton*> buttons = dialog.findChildren<QPushButton*>();
    const bool shows = std::any_of(
        buttons.cbegin(), buttons.cend(), [](const QPushButton* button) {
          return button->text().contains(QStringLiteral("Show Release")) &&
                 button->isVisible();
        });
    return std::pair(label->text(), shows);
  };
  auto [text, shows] = check(QStringLiteral("1.4.0-qhostty5"));
  QVERIFY2(text.contains(QStringLiteral("1.4.0-qhostty6 is available")),
           qPrintable(text));
  QVERIFY(shows);
  // Nothing about the user or the version.
  QVERIFY(request.toLower().contains("user-agent: qhostty\r\n"));
  QVERIFY(!request.contains("qhostty5"));

  std::tie(text, shows) = check(QStringLiteral("1.4.0-qhostty6"));
  QVERIFY2(text.contains(QStringLiteral("up to date")), qPrintable(text));
  QVERIFY(!shows);
  std::tie(text, shows) = check(QStringLiteral("unstable-2026"));
  QVERIFY2(text.contains(QStringLiteral("development")), qPrintable(text));
  QVERIFY(shows);
  body = R"({"tag_name": "../../evil"})";
  std::tie(text, shows) = check(QStringLiteral("1.4.0-qhostty5"));
  QVERIFY(!shows);
  body = "not JSON";
  std::tie(text, shows) = check(QStringLiteral("1.4.0-qhostty5"));
  QVERIFY(!shows);
}

void WindowActionsTest::splitsTerminalWithId() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  TerminalTab* tab = window.currentTab();
  const TerminalWidget* terminal = tab->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const quint64 id = ghostty_surface_id(terminal->surface());
  window.addTab();
  ghostty.activate(
      {QStringLiteral("qhostty"), QStringLiteral("+new-split"),
       QStringLiteral("--surface-id=0x%1").arg(id, 16, 16, QLatin1Char('0'))},
      QDir::currentPath());
  QCOMPARE(tab->terminals().size(), 2);
  QCOMPARE(window.currentTab()->terminals().size(), 1);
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
  auto* splitter =
      qobject_cast<QSplitter*>(source->parentWidget()->parentWidget());
  QVERIFY(splitter != nullptr);
  QTRY_VERIFY(std::abs(source->width() - second->width()) <= 2);
  QTRY_VERIFY(source->width() + second->width() >= total - 2);

  const int half = second->width();
  TerminalWidget* third = tab->newSplit(second, GHOSTTY_SPLIT_DIRECTION_LEFT);
  QVERIFY(third != nullptr);
  QCOMPARE(third->parentWidget()->parentWidget(), splitter);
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
  const QSize before = window.size();
  QVERIFY(window.handleAction(source, action).value_or(false));
  QCOMPARE(window.size(), before);
  window.show();
  window.setWindowState(Qt::WindowMaximized);
  ghostty_action_s fullscreen = {};
  fullscreen.tag = GHOSTTY_ACTION_TOGGLE_FULLSCREEN;
  QVERIFY(window.handleAction(source, fullscreen).value_or(false));
  QVERIFY(window.isFullScreen());
  QVERIFY(window.handleAction(source, fullscreen).value_or(false));
  QCOMPARE(window.windowState(), Qt::WindowMaximized);
  window.setWindowState(Qt::WindowNoState);
  action.action.resize_window = {500, 0};
  QVERIFY(window.handleAction(source, action).value_or(false));
  QTRY_COMPARE(source->contentsRect().width(), 500);
  QCOMPARE(window.height(), before.height());
  action.action.resize_window = {100000, 100000};
  QVERIFY(window.handleAction(source, action).value_or(false));
  QVERIFY(window.width() <= window.screen()->availableSize().width());

  window.addTab();
  action.action.resize_window = {400, 300};
  QVERIFY(!window.handleAction(source, action).value_or(true));
  {
    MainWindow quickTerminal(&ghostty, nullptr, {}, true,
                             MainWindow::Role::QuickTerminal);
    QVERIFY(
        !quickTerminal
             .handleAction(quickTerminal.currentTab()->activeTerminal(), action)
             .value_or(true));
  }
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
  auto* list = palette.findChild<QTreeWidget*>();
  QCOMPARE(list->topLevelItemCount(), palette.entryCount());
  // The arrow keys move through the list while the search field has the focus.
  const QTreeWidgetItem* first = list->currentItem();
  QTest::keyClick(palette.findChild<QLineEdit*>(), Qt::Key_Down);
  QVERIFY(list->currentItem() != first);
  const QList<QTreeWidgetItem*> newTab =
      list->findItems(QStringLiteral("New Tab"), Qt::MatchExactly);
  QCOMPARE(newTab.size(), 1);
  QCOMPARE(
      newTab.constFirst()->text(1),
      qhostty::shortcutForAction(source->config(), QStringLiteral("new_tab"))
          .toString(QKeySequence::NativeText));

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

namespace {
// Splits the active terminal and zooms the new split.
TerminalWidget* openZoomedSplit(MainWindow* window) {
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_NEW_SPLIT;
  action.action.new_split = GHOSTTY_SPLIT_DIRECTION_RIGHT;
  if (!window->handleAction(window->activeTerminal(), action).value_or(false)) {
    return nullptr;
  }
  TerminalWidget* split = window->activeTerminal();
  action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM;
  return window->handleAction(split, action).value_or(false) ? split : nullptr;
}
}  // namespace

void WindowActionsTest::endsZoomOnNavigation() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();
  TerminalWidget* second = openZoomedSplit(&window);
  QVERIFY(second != nullptr);
  QVERIFY(second != first);
  QVERIFY(first->parentWidget()->isHidden());

  // Without split-preserve-zoom = navigation, moving to another split ends
  // the zoom, as in Ghostty.
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_GOTO_SPLIT;
  action.action.goto_split = GHOSTTY_GOTO_SPLIT_PREVIOUS;
  QVERIFY(window.handleAction(second, action).value_or(false));
  QCOMPARE(tab->activeTerminal(), first);
  QVERIFY(!first->parentWidget()->isHidden());
  QVERIFY(!second->parentWidget()->isHidden());
}

void WindowActionsTest::keepsZoomOnNavigationWhenConfigured() {
  const ConfigHome config("split-preserve-zoom = navigation\n");
  QVERIFY(config.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();
  TerminalWidget* second = openZoomedSplit(&window);
  QVERIFY(second != nullptr);

  // The zoom moves to the split that gets focus.
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_GOTO_SPLIT;
  action.action.goto_split = GHOSTTY_GOTO_SPLIT_PREVIOUS;
  QVERIFY(window.handleAction(second, action).value_or(false));
  QCOMPARE(tab->activeTerminal(), first);
  QVERIFY(!first->parentWidget()->isHidden());
  QVERIFY(second->parentWidget()->isHidden());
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

void WindowActionsTest::movesSplitToNewWindow() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.resize(700, 500);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();

  // The only terminal of a tab stays.
  emit first->newWindowRequested();
  QCOMPARE(ghostty.windows().size(), 1);

  TerminalWidget* second = tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  emit second->newWindowRequested();
  QCOMPARE(ghostty.windows().size(), 2);
  QCOMPARE(tab->terminals(), QList<TerminalWidget*>{first});
  MainWindow* moved = ghostty.windows().last();
  QCOMPARE(moved->size(), window.size());
  QCOMPARE(moved->currentTab()->terminals(), QList<TerminalWidget*>{second});
  delete moved;
}

void WindowActionsTest::showsSplitHeaders() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  QVERIFY(!ghostty.isEnabled(GhosttyApp::Preference::SplitHeaders));
  MainWindow window(&ghostty);
  window.show();
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();
  ghostty.setEnabled(GhosttyApp::Preference::SplitHeaders, true);
  const auto header = [](const TerminalWidget* terminal) {
    return SplitPane::of(terminal)->header();
  };
  // A single terminal needs no header.
  QVERIFY(header(first)->isHidden());

  TerminalWidget* second = tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  QVERIFY(!header(first)->isHidden());
  QVERIFY(!header(second)->isHidden());
  first->setTitle(QStringLiteral("build"));
  QCOMPARE(header(first)->toolTip(), QStringLiteral("build"));
  first->reportProgram({.state = GHOSTTY_PROGRAM_STATE_BLOCKED});
  QTRY_COMPARE(header(first)->toolTip(),
               QStringLiteral("build\nWaiting for Input"));

  if (first->surface() != nullptr) {
    QTRY_VERIFY(first->isVisible() && second->isVisible());
    // The buttons are for their split, and not for the active one.
    header(first)
        ->findChild<QToolButton*>(QStringLiteral("qhostty-split-header-zoom"))
        ->click();
    QTRY_VERIFY(first->isVisible() && !second->isVisible());
    QVERIFY(!header(first)->isHidden());
    header(first)
        ->findChild<QToolButton*>(QStringLiteral("qhostty-split-header-zoom"))
        ->click();
    QTRY_VERIFY(second->isVisible());
  }

  // The headers follow the terminals to another tab.
  emit second->newTabRequested();
  QVERIFY(header(first)->isHidden());
  QVERIFY(header(second)->isHidden());
  ghostty.setEnabled(GhosttyApp::Preference::SplitHeaders, false);
  tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_DOWN);
  QVERIFY(header(first)->isHidden());
}

void WindowActionsTest::restoresWindows() {
  QTemporaryDir directory;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  QJsonObject state;
  {
    MainWindow window(&ghostty);
    window.resize(700, 500);
    window.addTab({.directory = directory.path()});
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

  MainWindow window(&ghostty, nullptr, {}, false);
  window.restoreState(
      QJsonDocument::fromJson(QJsonDocument(state).toJson()).object());
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QCOMPARE(window.size(), QSize(700, 500));
  QCOMPARE(tabBar->count(), 3);
  QCOMPARE(tabBar->currentIndex(), 1);
  QCOMPARE(tabBar->tabText(1), QStringLiteral("work"));

  TerminalTab* tab = window.currentTab();
  tab->setTitleOverride({});
  QCOMPARE(tabBar->tabText(1), directory.path());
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
  QCOMPARE(inner->widget(0), SplitPane::of(tab->activeTerminal()));
}

void WindowActionsTest::closesSplitsAtOnce() {
  const ConfigHome home("confirm-close-surface = false\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalTab* tab = window.currentTab();
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  for (const auto direction :
       {GHOSTTY_SPLIT_DIRECTION_RIGHT, GHOSTTY_SPLIT_DIRECTION_DOWN}) {
    const TerminalWidget* split =
        tab->newSplit(tab->activeTerminal(), direction);
    QVERIFY(split != nullptr);
    QTRY_VERIFY(split->surface() != nullptr);
  }

  // Without the event loop in between, as for keys that come together.
  for (int remaining = 2; remaining > 0; --remaining) {
    const TerminalWidget* closing = tab->activeTerminal();
    QVERIFY(tab->activeTerminal()->runBindingAction(
        QStringLiteral("close_surface")));
    QCOMPARE(tab->terminals().size(), remaining);
    QVERIFY(tab->activeTerminal() != closing);
  }
  // The closed terminals must go before the application.
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

namespace {
bool perform(GhosttyApp& ghostty, ghostty_action_tag_e tag) {
  return tag == GHOSTTY_ACTION_UNDO ? ghostty.closedItems()->undo()
                                    : ghostty.closedItems()->redo();
}

QList<int> splitSizes(const TerminalTab* tab) {
  QList<int> result;
  for (const QSplitter* splitter : tab->findChildren<QSplitter*>()) {
    result += splitter->sizes();
  }
  return result;
}
}  // namespace

void WindowActionsTest::reopensClosedTab() {
  const ConfigHome home("undo-timeout = 1m\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.addTab();
  window.addTab();
  window.show();
  TerminalTab* tab = window.tabs().at(1);
  const QPointer<TerminalWidget> terminal = tab->activeTerminal();
  tab->setTitleOverride(QStringLiteral("work"));
  QVERIFY(!perform(ghostty, GHOSTTY_ACTION_UNDO));

  window.removeTab(tab);
  QCOMPARE(window.tabs().size(), 2);
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(window.tabs().size(), 3);
  QCOMPARE(window.tabs().at(1), tab);
  QCOMPARE(window.currentTab(), tab);
  QCOMPARE(tab->activeTerminal(), terminal.data());
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QCOMPARE(tabBar->tabText(1), QStringLiteral("work"));

  QVERIFY(perform(ghostty, GHOSTTY_ACTION_REDO));
  QCOMPARE(window.tabs().size(), 2);
  QVERIFY(!perform(ghostty, GHOSTTY_ACTION_REDO));
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(window.tabs().at(1), tab);
}

void WindowActionsTest::reopensClosedSplits() {
  const ConfigHome home("undo-timeout = 1m\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.resize(900, 700);
  window.show();
  // Left, and on the right one above the other.
  TerminalTab* tab = window.currentTab();
  TerminalWidget* left = tab->activeTerminal();
  TerminalWidget* top = tab->newSplit(left, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  TerminalWidget* bottom = tab->newSplit(top, GHOSTTY_SPLIT_DIRECTION_DOWN);
  QCoreApplication::processEvents();
  tab->findChild<QSplitter*>()->setSizes({300, 599});
  const QList<TerminalWidget*> order = {left, top, bottom};
  QCOMPARE(tab->terminals(), order);
  const QList<int> sizes = splitSizes(tab);

  for (TerminalWidget* closing : order) {
    tab->closeTerminal(closing);
    QCOMPARE(tab->terminals().size(), 2);
    // The splitters without content go with the next events.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
    QCoreApplication::processEvents();
    QCOMPARE(tab->terminals(), order);
    QCOMPARE(tab->activeTerminal(), closing);
    QCOMPARE(splitSizes(tab), sizes);
  }

  // The last closed split comes back first.
  tab->closeTerminal(bottom);
  tab->closeTerminal(top);
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(tab->terminals(), order);

  // The tab of the split is gone.
  window.addTab();
  tab->closeTerminal(bottom);
  delete tab;
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(TerminalTab::tabOf(bottom)->terminals().size(), 1);
}

void WindowActionsTest::reopensClosedWindow() {
  const ConfigHome home("undo-timeout = 1m\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow* other = ghostty.createWindow();
  QPointer<MainWindow> closing = ghostty.createWindow();
  closing->addTab();
  closing->addTab();
  closing->resize(640, 480);
  const QList<TerminalTab*> tabs = closing->tabs();
  auto* tabBar = closing->findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  tabBar->setCurrentIndex(1);
  closing->closeConfirmed();
  QTRY_VERIFY(closing == nullptr);

  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(ghostty.windows().size(), 2);
  MainWindow* reopened = ghostty.windows().constLast();
  QCOMPARE(reopened->tabs(), tabs);
  QCOMPARE(reopened->currentTab(), tabs.at(1));
  QCOMPARE(reopened->size(), QSize(640, 480));

  // The window closes with its last tab, and comes back with it.
  reopened->removeTab(tabs.at(0));
  reopened->removeTab(tabs.at(1));
  closing = reopened;
  reopened->removeTab(tabs.at(2));
  QTRY_VERIFY(closing == nullptr);
  QVERIFY(perform(ghostty, GHOSTTY_ACTION_UNDO));
  QCOMPARE(ghostty.windows().constLast()->tabs(), {tabs.at(2)});

  // Without another window, the application ends.
  closing = ghostty.windows().constLast();
  closing->closeConfirmed();
  QVERIFY(ghostty.closedItems()->canUndo());
  other->closeConfirmed();
  QTRY_VERIFY(!ghostty.closedItems()->canUndo());
}

void WindowActionsTest::endsClosedTerminals() {
  for (const QByteArray& timeout : {QByteArray("0s"), QByteArray("300ms")}) {
    const ConfigHome home("undo-timeout = " + timeout + "\n");
    QVERIFY(home.isValid());
    GhosttyApp ghostty;
    QVERIFY(ghostty.initialize());
    MainWindow window(&ghostty);
    window.addTab();
    window.show();
    const QPointer<TerminalTab> tab = window.currentTab();
    window.removeTab(tab);
    QCOMPARE(ghostty.closedItems()->canUndo(), timeout != "0s");
    QTRY_VERIFY(tab == nullptr);
    QVERIFY(!perform(ghostty, GHOSTTY_ACTION_UNDO));
  }
}

void WindowActionsTest::keepsProcessOfClosedTab() {
  const ConfigHome home(
      "undo-timeout = 1m\nconfirm-close-surface = false\n"
      "keybind = ctrl+alt+z=performable:undo\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  window.addTab();
  TerminalTab* tab = window.currentTab();
  const TerminalWidget* terminal = tab->activeTerminal();
  QTRY_VERIFY(terminal->surface() != nullptr);
  const ghostty_surface_t surface = terminal->surface();
  QVERIFY(tab->activeTerminal()->runBindingAction(QStringLiteral("close_tab")));
  QTRY_COMPARE(window.tabs().size(), 1);
  QTest::qWait(100);
  QVERIFY(window.currentTab()->activeTerminal()->runBindingAction(
      QStringLiteral("undo")));
  QCOMPARE(window.currentTab(), tab);
  QTRY_VERIFY(terminal->isVisible());
  QCOMPARE(terminal->surface(), surface);
  QVERIFY(!ghostty_surface_process_exited(surface));

  // A shell that ends by itself cannot come back.
  QVERIFY(
      tab->activeTerminal()->runBindingAction(QStringLiteral("text:exit\\n")));
  QTRY_COMPARE_WITH_TIMEOUT(window.tabs().size(), 1, 10000);
  QVERIFY(!ghostty.closedItems()->canUndo());
}

void WindowActionsTest::asksOnceForAllTabs() {
  const ConfigHome home("confirm-close-surface = always\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  // A terminal starts when its tab is shown for the first time.
  for (int added = 0; added < 2; ++added) {
    window.addTab();
    QTRY_VERIFY(window.currentTab()->activeTerminal()->surface() != nullptr);
  }
  QTRY_VERIFY(window.currentTab()->activeTerminal()->hasRunningProcess());

  int questions = 0;
  QString title;
  const auto answerNext = [&](QMessageBox::StandardButton answer) {
    answerNextQuestion(answer, [&questions, &title](const QMessageBox& box) {
      ++questions;
      title = box.windowTitle();
    });
  };
  answerNext(QMessageBox::Cancel);
  QVERIFY(!window.canClose());
  QCOMPARE(questions, 1);
  answerNext(QMessageBox::Close);
  QVERIFY(window.canClose());
  QCOMPARE(questions, 2);

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_CLOSE_TAB;
  action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER;
  answerNext(QMessageBox::Close);
  QCOMPARE(window.handleAction(window.currentTab()->activeTerminal(), action),
           std::optional(true));
  QCOMPARE(questions, 3);
  QCOMPARE(title, QStringLiteral("Close tabs?"));
  QCOMPARE(window.tabs().size(), 1);

  action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_THIS;
  answerNext(QMessageBox::Cancel);
  QCOMPARE(window.handleAction(window.currentTab()->activeTerminal(), action),
           std::optional(true));
  QCOMPARE(questions, 4);
  QCOMPARE(title, QStringLiteral("Close tab?"));
  QCOMPARE(window.tabs().size(), 1);
}

void WindowActionsTest::asksAgainForNewTerminals() {
  const ConfigHome home("confirm-close-surface = always\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  if (window.currentTab()->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  QTRY_VERIFY(window.currentTab()->activeTerminal()->hasRunningProcess());

  int questions = 0;
  answerNextQuestion(QMessageBox::Close, [&](const QMessageBox&) {
    ++questions;
    // As a script does with qhostty +new-tab.
    window.addTab();
    QVERIFY(QTest::qWaitFor([&window] {
      return window.currentTab()->activeTerminal()->hasRunningProcess();
    }));
    answerNextQuestion(QMessageBox::Cancel,
                       [&questions](const QMessageBox&) { ++questions; });
  });
  QVERIFY(!window.canClose());
  QCOMPARE(questions, 2);
}

void WindowActionsTest::stopsAskingBeforeClose() {
  const ConfigHome home("confirm-close-surface = always\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  answerNextQuestion(QMessageBox::Close, [](const QMessageBox& box) {
    box.checkBox()->setChecked(true);
  });
  QVERIFY(ghostty.askToClose(nullptr, qhostty::CloseScope::Window, {}));
  QFile file(qhostty::ConfigStore::defaultPath());
  QVERIFY(file.open(QIODevice::ReadOnly));
  const QByteArray text = file.readAll();
  QVERIFY2(text.contains("confirm-close-surface = false"), text.constData());
  QVERIFY(!text.contains("always"));
}

void WindowActionsTest::namesRunningPrograms() {
  const auto question = [](const QStringList& programs) {
    QString text;
    answerNextQuestion(QMessageBox::Cancel,
                       [&text](const QMessageBox& box) { text = box.text(); });
    const qhostty::CloseAnswer answer =
        qhostty::askToClose(nullptr, qhostty::CloseScope::Tab, programs);
    return answer == qhostty::CloseAnswer::Keep ? text : QString();
  };
  QCOMPARE(
      question({}),
      QStringLiteral("One or more processes are still running in this tab."));
  QCOMPARE(question({QStringLiteral("vim"), QStringLiteral("vim")}),
           QStringLiteral("vim is still running."));
  QCOMPARE(question({QStringLiteral("vim"), QStringLiteral("make")}),
           QStringLiteral("These programs are still running: vim, make"));
}

void WindowActionsTest::showsCommandPalette() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.show();
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_TOGGLE_COMMAND_PALETTE;
  QVERIFY(window.handleAction(terminal, action).value_or(false));
  QPointer<CommandPalette> palette = window.findChild<CommandPalette*>();
  QVERIFY(palette != nullptr);
  QVERIFY(palette->isVisible());
  QVERIFY(palette->parentWidget()->rect().contains(palette->geometry()));
  QTest::keyClick(palette->findChild<QLineEdit*>(), Qt::Key_Escape);
  QTRY_VERIFY(palette == nullptr);
}

void WindowActionsTest::fillsGlobalMenu() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  QMenuBar bar;
  qhostty::fillMenuBar(&bar, &window, &ghostty);
  QStringList titles;
  for (const QAction* action : bar.actions()) {
    titles.append(action->text());
  }
  QCOMPARE(titles,
           QStringList({QStringLiteral("File"), QStringLiteral("Edit"),
                        QStringLiteral("View"), QStringLiteral("Split"),
                        QStringLiteral("Settings"), QStringLiteral("Help")}));

  // The entries of both menus have a text, but no shortcut that takes the key
  // from the terminal.
  const auto* contextMenu = window.activeTerminal()->findChild<QMenu*>(
      QStringLiteral("qhostty-context-menu"), Qt::FindDirectChildrenOnly);
  QVERIFY(contextMenu != nullptr);
  const QList<QAction*> actions =
      bar.findChildren<QAction*>() + contextMenu->findChildren<QAction*>();
  int entries = 0;
  for (const QAction* action : actions) {
    if (!action->data().toString().isEmpty()) {
      ++entries;
      QVERIFY2(!action->text().isEmpty(),
               qUtf8Printable(action->data().toString()));
      QVERIFY(action->shortcut().isEmpty());
    }
  }
  // 25 in the global menu and 22 in the context menu.
  QCOMPARE(entries, 47);
}

void WindowActionsTest::showsKeybindsInMenu() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  const auto apply = [&window](const QByteArray& text) {
    return changeConfig(window.activeTerminal(), text);
  };
  QMenu menu;
  const QAction* entry =
      qhostty::addBindingAction(&menu, &window, QStringLiteral("new_tab"));

  QVERIFY(apply("keybind = clear\nkeybind = ctrl+shift+f9=new_tab\n"));
  emit menu.aboutToShow();
  QCOMPARE(entry->text(), QStringLiteral("New Tab\tCtrl+Shift+F9"));
  QVERIFY(apply("keybind = clear\n"));
  emit menu.aboutToShow();
  QCOMPARE(entry->text(), QStringLiteral("New Tab"));

  // The entry follows the current tab.
  window.addTab();
  QVERIFY(apply("keybind = clear\nkeybind = ctrl+f8=new_tab\n"));
  emit menu.aboutToShow();
  QCOMPARE(entry->text(), QStringLiteral("New Tab\tCtrl+F8"));
}

void WindowActionsTest::listsVersions() {
  const QString text = AboutDialog::versionText();
  QVERIFY(text.contains(QStringLiteral("Ghostty: 1.")));
  QVERIFY(text.contains(QString::fromLatin1(qVersion())));
}

void WindowActionsTest::hidesQuickTerminalOnFocusLoss() {
  const ConfigHome home("quick-terminal-autohide = true\n");
  QVERIFY(home.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  ghostty.toggleQuickTerminal();
  const QList<QWidget*> windows = QApplication::topLevelWidgets();
  const auto found =
      std::find_if(windows.cbegin(), windows.cend(), [](QWidget* widget) {
        const auto* window = qobject_cast<MainWindow*>(widget);
        return window != nullptr && window->isQuickTerminal();
      });
  QVERIFY(found != windows.cend());
  QWidget* quick = *found;
  if (!QTest::qWaitForWindowActive(quick, 2000)) {
    QSKIP("The platform does not activate windows");
  }

  constexpr int longerThanDelay = 200;
  {
    QDialog palette(quick);
    palette.show();
    QVERIFY(QTest::qWaitForWindowActive(&palette));
    QTest::qWait(longerThanDelay);
    QVERIFY(quick->isVisible());
  }
  {
    QDialog question(quick);
    question.open();
    QVERIFY(QTest::qWaitForWindowActive(&question));
    QTest::qWait(longerThanDelay);
    QVERIFY(quick->isVisible());
  }
  // The compositor gives the focus to a new window.
  QWidget other;
  other.resize(200, 200);
  other.show();
  other.activateWindow();
  if (!QTest::qWaitFor([&other] {
        return QGuiApplication::focusWindow() == other.windowHandle();
      })) {
    QSKIP("The platform refuses the activation");
  }
  QTRY_VERIFY(!quick->isVisible());
}

void WindowActionsTest::fadesSplitHandle() {
  QWidget window;
  window.resize(200, 100);
  SplitHandle handle(&window);
  handle.resize(handle.sizeHint());
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  QCOMPARE(handle.opacity(), 0.0);
  const QPointF inside = handle.rect().center();
  QEnterEvent enter(inside, inside, handle.mapToGlobal(inside));
  QApplication::sendEvent(&handle, &enter);
  QTRY_COMPARE(handle.opacity(), 1.0);
  QEvent leave(QEvent::Leave);
  QApplication::sendEvent(&handle, &leave);
  QTRY_COMPARE(handle.opacity(), 0.0);
}

QHOSTTY_TEST_MAIN(WindowActionsTest)
#include "tst_WindowActions.moc"
