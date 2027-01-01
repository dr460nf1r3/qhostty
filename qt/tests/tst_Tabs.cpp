#include "Containers.h"
#include "EmbeddedTabs.h"
#include "GhosttyApp.h"
#include "LauncherProgress.h"
#include "Layouts.h"
#include "MainWindow.h"
#include "Notifications.h"
#include "OutputMonitor.h"
#include "PanelBackground.h"
#include "PresetDialog.h"
#include "Presets.h"
#include "ProgramStatus.h"
#include "TabBar.h"
#include "TabColorRules.h"
#include "TabColors.h"
#include "TabOverview.h"
#include "TabSearch.h"
#include "TabSet.h"
#include "TerminalStart.h"
#include "TerminalTab.h"
#include "TerminalText.h"
#include "TerminalWidget.h"
#include "TestSupport.h"

#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFileInfo>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPalette>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QShortcut>
#include <QStackedWidget>
#include <QSurfaceFormat>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>
#include <QtTest>

#include <csignal>
#include <cstdlib>

#include <memory>
#include <optional>

namespace {

constexpr auto transparentConfig =
    "background-opacity = 0.5\nbackground-blur = true\n";

// Applies the configuration that the text sets.
bool applyConfig(MainWindow* window, const QByteArray& contents) {
  ghostty_config_t config = configFromText(contents);
  if (config == nullptr) {
    return false;
  }
  window->applyConfig(config);
  ghostty_config_free(config);
  return true;
}

// Shows new embedded tabs in the dock of the host.
EmbeddedTabs* addDockedTabs(QMainWindow* host, QDockWidget* dock) {
  auto app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
  if (!app->initialize()) {
    return nullptr;
  }
  auto* tabs = new EmbeddedTabs(std::move(app));
  dock->setWidget(tabs);
  host->addDockWidget(Qt::BottomDockWidgetArea, dock);
  return tabs;
}

// Creates transparent tabs when it is shown, as the panel of Dolphin does.
class LazyPanel final : public QWidget {
 public:
  using QWidget::QWidget;

  EmbeddedTabs* tabs = nullptr;
  int shown = 0;

 protected:
  void showEvent(QShowEvent* event) override {
    ++shown;
    if (tabs == nullptr) {
      auto app =
          std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
      ghostty_config_t config = configFromText(transparentConfig);
      if (app->initialize() && config != nullptr) {
        tabs = new EmbeddedTabs(std::move(app), this);
        tabs->findChild<PanelBackground*>()->applyConfig(config);
        (new QVBoxLayout(this))->addWidget(tabs);
      }
      ghostty_config_free(config);
    }
    QWidget::showEvent(event);
  }
};

// Keeps the tabs in a list, without a tab bar.
class FakeHost final : public TabHost {
  Q_DISABLE_COPY_MOVE(FakeHost)

 public:
  FakeHost() = default;
  ~FakeHost() { qDeleteAll(all); }

  [[nodiscard]] QList<TerminalTab*> tabs() const override { return all; }
  [[nodiscard]] int currentTabIndex() const override { return current; }
  void setCurrentTab(int index) override { current = index; }
  void moveTab(int from, int to) override { all.move(from, to); }
  void setTabTitle(int index, const QString& title) override {
    titles.append(QString::number(index) + u':' + title);
  }
  void openNewTab(const qhostty::TerminalStart& start) override {
    contexts.append(start.context);
  }
  void moveToNewTab(TerminalWidget* terminal) override { moved = terminal; }
  void discardTab(TerminalTab* tab) override {
    all.removeOne(tab);
    current = 0;
    tab->deleteLater();
  }
  void closeEmpty() override { ++emptied; }
  void presentCurrentTab() override { ++presented; }

  QList<TerminalTab*> all;
  QStringList titles;
  QList<ghostty_surface_context_e> contexts;
  TerminalWidget* moved = nullptr;
  int current = 0;
  int emptied = 0;
  int presented = 0;
};

}  // namespace

class TabsTest final : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void controlsTabBarVisibility();
  void colorsTabs();
  void showsTabOverview();
  void handlesTabBarClicks();
  void showsTabMenu();
  void stylesTabBar();
  void colorsTabsWithOutputAlerts();
  void showsCommandStatus();
  void ordersProgramStatuses();
  void showsProgramStatus();
  void showsProgramProgress();
  void showsStatusOnEmbeddedTab();
  void opensHomeInsteadOfDeletedDirectory();
  void alignsTabIcons();
  void switchesTabsByHorizontalScroll();
  void insertsNewTabs();
  void focusesTabAfterClose();
  void switchesTabsInLastUsedOrder();
  void sharesInput();
  void typesInAllTabs();
  void colorsTabsByRules();
  void marksContainers();
  void searchesAllTabs();
  void sendsDroppedFiles();
  void keepsHostWindow();
  void preparesHiddenHost();
  void preparesHostBeforeItAppears();
  void makesHostTransparent();
  void restoresLayouts();
  void keepsAmpersandInTitle();
  void putsEmbeddedTabAtEnd();
  void embedsTabs();
  void sharesTabActions();
  void asksOnceForEmbeddedTabs();
  void opensPresets();
  void findsInputPeers();
};

void TabsTest::initTestCase() {
  // Qt Test handles this signal, but Ghostty has to ignore it when a program
  // ends.
  std::signal(SIGPIPE, SIG_IGN);
}

void TabsTest::controlsTabBarVisibility() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  QVERIFY(tabBar != nullptr);

  QVERIFY(applyConfig(&window, "window-show-tab-bar = auto\n"));
  QVERIFY(tabBar->isHidden());
  auto* newTab =
      window.findChild<QToolButton*>(QStringLiteral("qhostty-new-tab"));
  QVERIFY(newTab->parentWidget()->isHidden());

  window.addTab();
  QVERIFY(!tabBar->isHidden());
  QVERIFY(!newTab->parentWidget()->isHidden());

  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_CLOSE_TAB;
  QVERIFY(window.handleAction(window.currentTab()->activeTerminal(), action)
              .value_or(false));
  QCOMPARE(tabBar->count(), 1);
  QVERIFY(tabBar->isHidden());

  QVERIFY(changeConfig(window.currentTab()->activeTerminal(),
                       "window-show-tab-bar = always\n"));
  QVERIFY(!tabBar->isHidden());

  window.addTab();
  QCOMPARE(tabBar->count(), 2);
  QVERIFY(changeConfig(window.currentTab()->activeTerminal(),
                       "window-show-tab-bar = never\n"));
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
  MainWindow window(&ghostty);
  QVERIFY(applyConfig(&window, "gtk-wide-tabs = false\n"));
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
  auto* newTab =
      window.findChild<QToolButton*>(QStringLiteral("qhostty-new-tab"));
  // Presets, places, SSH hosts, containers and layouts.
  QCOMPARE(newTab->menu()->actions().size(), 5);
  const auto* containers = newTab->menu()->findChild<QMenu*>(
      QStringLiteral("qhostty-container-menu"));
  QVERIFY(containers != nullptr);
  QCOMPARE(containers->menuAction()->isVisible(),
           qhostty::ContainerList::isAvailable());
  newTab->click();
  QCOMPARE(tabBar->count(), 4);
}

void TabsTest::showsTabMenu() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  window.addTab();
  window.addTab();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* middle = window.tabs().at(1);
  emit tabBar->customContextMenuRequested(tabBar->tabRect(1).center());
  const auto* menu = window.findChild<QMenu*>({}, Qt::FindDirectChildrenOnly);
  QVERIFY(menu != nullptr);
  QAction* closeOthers = menu->actions().constLast();
  QVERIFY(closeOthers->isEnabled());
  closeOthers->trigger();
  QCOMPARE(window.tabs(), QList<TerminalTab*>{middle});
}

void TabsTest::stylesTabBar() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));

  QVERIFY(applyConfig(
      &window,
      "window-theme = ghostty\nbackground = #102030\nforeground = #f0e0d0\n"
      "window-title-font-family = Some Font\n"));
  QCOMPARE(tabBar->palette().color(QPalette::Window), QColor(0x10, 0x20, 0x30));
  QCOMPARE(tabBar->palette().color(QPalette::WindowText),
           QColor(0xf0, 0xe0, 0xd0));
  QCOMPARE(tabBar->font().family(), QStringLiteral("Some Font"));

  QVERIFY(applyConfig(&window,
                      "window-theme = ghostty\nbackground = #102030\n"
                      "window-titlebar-background = #405060\n"));
  QCOMPARE(tabBar->palette().color(QPalette::Window), QColor(0x40, 0x50, 0x60));

  QVERIFY(applyConfig(&window, "background = #102030\n"));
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

  const QColor text = tabBar->palette().color(QPalette::WindowText);
  const QColor alert = qhostty::tabAlertColor(text);
  QVERIFY(alert.isValid());
  QVERIFY(alert != text);
  emit first->activeTerminal()->outputAlerted();
  QCOMPARE(tabBar->tabTextColor(0), alert);
  emit window.currentTab()->activeTerminal()->outputAlerted();
  QVERIFY(!tabBar->tabTextColor(1).isValid());

  tabBar->setCurrentIndex(0);
  QVERIFY(!tabBar->tabTextColor(0).isValid());

  if (first->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  // New output marks a background tab, but not the current one.
  first->activeTerminal()->writeInput(QStringLiteral("sleep 1; echo done\r"));
  tabBar->setCurrentIndex(1);
  QVERIFY(!tabBar->tabTextColor(0).isValid());
  QTRY_COMPARE_WITH_TIMEOUT(tabBar->tabTextColor(0), alert, 8000);
  QVERIFY(!tabBar->tabTextColor(1).isValid());
  tabBar->setCurrentIndex(0);
  QVERIFY(!tabBar->tabTextColor(0).isValid());
}

void TabsTest::alignsTabIcons() {
  constexpr auto role = qhostty::TabColorRole::Link;
  TabBar tabBar;
  tabBar.setTabsClosable(false);
  tabBar.addTab({});
  tabBar.setMark(0, {.role = role});

  struct Rows {
    int first = -1;
    int last = -1;
  };
  // The rows of the picture in which the function accepts a color.
  const auto rowsWith = [](const QImage& image, auto accepts) {
    Rows rows;
    for (int y = 0; y < image.height(); ++y) {
      for (int x = 0; x < image.width(); ++x) {
        if (accepts(image.pixelColor(x, y))) {
          rows.first = rows.first < 0 ? y : rows.first;
          rows.last = y;
          break;
        }
      }
    }
    return rows;
  };
  const auto isNear = [](const QColor& color, const QColor& other) {
    // Also the soft edges.
    constexpr int tolerance = 130;
    return std::abs(color.red() - other.red()) < tolerance &&
           std::abs(color.green() - other.green()) < tolerance &&
           std::abs(color.blue() - other.blue()) < tolerance;
  };

  // Without a title, the icon is in the middle. The soft edges of letters can
  // look like it.
  const int iconEnd = (tabBar.sizeHint().width() + qhostty::tabIconSize) / 2;
  // The symbols come from other fonts.
  for (const QString& symbol :
       {QString(), QStringLiteral("✳ "), QStringLiteral("🟡 ✳ ")}) {
    tabBar.setTitle(0, symbol);
    const int before = tabBar.sizeHint().width();
    tabBar.setTitle(0, symbol + QStringLiteral("HHHH"));
    tabBar.resize(tabBar.sizeHint());
    const QImage picture = tabBar.grab().toImage();
    const qreal scale = picture.devicePixelRatio();
    const int start = qRound(before * scale);
    const QImage letters =
        picture.copy(start, 0, picture.width() - start, picture.height());
    const QImage sign =
        picture.copy(0, 0, qRound(iconEnd * scale), picture.height());
    const Rows icon = rowsWith(sign, [&](const QColor& color) {
      return isNear(color, qhostty::tabColor(role));
    });
    const Rows text = rowsWith(letters, [&](const QColor& color) {
      return isNear(color, tabBar.palette().color(QPalette::WindowText));
    });
    QVERIFY(icon.first >= 0 && text.first >= 0);
    QVERIFY2(std::abs(icon.first - text.first) <= scale &&
                 std::abs(icon.last - text.last) <= scale,
             qPrintable(QStringLiteral("icon %1-%2, text %3-%4")
                            .arg(icon.first)
                            .arg(icon.last)
                            .arg(text.first)
                            .arg(text.last)));
  }
}

void TabsTest::showsCommandStatus() {
  using qhostty::CommandStatus;
  constexpr auto preference = GhosttyApp::Preference::CommandStatus;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const auto restore =
      qScopeGuard([&] { ghostty.setEnabled(preference, true); });
  // As the shell integration reports a command.
  MainWindow window(
      &ghostty, nullptr,
      {.command = QStringLiteral(
           R"(sh -c 'while read code; do printf "\033]133;A\007\033]133;C\007"; read end; printf "\033]133;D;$code\007"; done')")});
  window.show();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* first = window.currentTab();
  TerminalWidget* terminal = first->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  terminal->writeInput(QStringLiteral("3\r"));
  window.addTab();
  // A command that runs has no sign.
  QCOMPARE(first->commandStatus(), CommandStatus::None);
  QVERIFY(tabBar->tabIcon(0).isNull());
  terminal->writeInput(QStringLiteral("\r"));
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Failed);
  QVERIFY(!tabBar->tabIcon(0).isNull());
  QVERIFY(tabBar->tabToolTip(0).endsWith(QStringLiteral("\nCommand Failed")));

  ghostty.setEnabled(preference, false);
  QCOMPARE(first->commandStatus(), CommandStatus::None);
  ghostty.setEnabled(preference, true);
  QCOMPARE(first->commandStatus(), CommandStatus::Failed);

  // The result is gone after the user saw the tab.
  tabBar->setCurrentIndex(0);
  QVERIFY(tabBar->tabIcon(0).isNull());
  tabBar->setCurrentIndex(1);
  QCOMPARE(first->commandStatus(), CommandStatus::None);
  terminal->writeInput(QStringLiteral("0\r\r"));
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Succeeded);
}

void TabsTest::ordersProgramStatuses() {
  using qhostty::ProgramStatus;
  const auto report = [](ghostty_program_state_e state, const QString& id) {
    return ProgramStatus{.state = state, .id = id};
  };
  qhostty::ProgramStatuses statuses;
  QCOMPARE(statuses.mostImportant(), nullptr);
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_BLOCKED, QStringLiteral("a/b")));
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_ERROR, QStringLiteral("ab")));
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_WORKING, {}));
  QCOMPARE(statuses.mostImportant()->id, QStringLiteral("a/b"));
  // Also clears the parts of the task, but not a task with a similar name.
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_CLEAR, QStringLiteral("a")));
  QCOMPARE(statuses.mostImportant()->id, QStringLiteral("ab"));
  QVERIFY(statuses.removeResults());
  QVERIFY(!statuses.removeResults());
  QCOMPARE(statuses.mostImportant()->state, GHOSTTY_PROGRAM_STATE_WORKING);
  QVERIFY(statuses.removeUnfinished());
  QCOMPARE(statuses.mostImportant(), nullptr);

  // The last one of two equal ones.
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_DONE, QStringLiteral("a")));
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_DONE, QStringLiteral("b")));
  QCOMPARE(statuses.mostImportant()->id, QStringLiteral("b"));
  statuses.apply(report(GHOSTTY_PROGRAM_STATE_CLEAR, {}));
  QCOMPARE(statuses.mostImportant(), nullptr);

  qhostty::ProgramReports reports;
  QVERIFY(reports.add(report(GHOSTTY_PROGRAM_STATE_CLEAR, {})));
  for (int count = 0; count < 1000; ++count) {
    QVERIFY(!reports.add(report(GHOSTTY_PROGRAM_STATE_WORKING, {})));
  }
  QCOMPARE(reports.take().size(), 2);
  QVERIFY(reports.take().isEmpty());
}

void TabsTest::showsProgramStatus() {
  using qhostty::CommandStatus;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  // Prints each line that it gets as a report.
  MainWindow window(
      &ghostty, nullptr,
      {.command = QStringLiteral(
           R"(sh -c 'while read report; do printf "\033]7501;$report\007"; done')")});
  window.show();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  TerminalTab* first = window.currentTab();
  TerminalWidget* terminal = first->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  window.addTab();
  const auto report = [terminal](const QByteArray& text) {
    terminal->writeInput(QString::fromUtf8(text) + u'\r');
  };
  report("state=working:progress=40");
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Working);
  QVERIFY(!tabBar->tabIcon(0).isNull());
  QCOMPARE(first->statusText(), QStringLiteral("Working (40%)"));

  report("state=blocked:kind=permission:msg=" +
         QByteArray("Run <b>make</b>?").toBase64());
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Waiting);
  QCOMPARE(first->statusText(),
           QStringLiteral("Waiting for Approval\nRun <b>make</b>?"));
  // Qt must not read the texts of a program as HTML.
  QVERIFY(tabBar->tabToolTip(0).endsWith(first->statusText()));
  terminal->setTitle(QStringLiteral("<b>title</b>"));
  QVERIFY(tabBar->tabToolTip(0).contains(QStringLiteral("&lt;b&gt;title")));
  QVERIFY(tabBar->tabToolTip(0).contains(QStringLiteral("&lt;b&gt;make")));

  // The user did not answer, so the sign comes back.
  tabBar->setCurrentIndex(0);
  QCOMPARE(first->commandStatus(), CommandStatus::None);
  tabBar->setCurrentIndex(1);
  QCOMPARE(first->commandStatus(), CommandStatus::Waiting);

  // A result is gone after the user saw it.
  report("state=done");
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Succeeded);
  QCOMPARE(first->statusText(), QStringLiteral("Done"));
  tabBar->setCurrentIndex(0);
  tabBar->setCurrentIndex(1);
  QCOMPARE(first->commandStatus(), CommandStatus::None);

  // The end of the program ends its work.
  report("state=working");
  QTRY_COMPARE(first->commandStatus(), CommandStatus::Working);
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_COMMAND_FINISHED;
  action.action.command_finished.exit_code = -1;
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCOMPARE(first->commandStatus(), CommandStatus::None);
}

void TabsTest::showsProgramProgress() {
  using qhostty::ProgramStatus;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  const auto* bar =
      terminal->findChild<QProgressBar*>(QStringLiteral("qhostty-progress"));
  QVERIFY(bar != nullptr);
  const auto taskbar = [&ghostty] {
    return ghostty.launcherProgress()->total();
  };

  ProgramStatus status = {.state = GHOSTTY_PROGRAM_STATE_WORKING,
                          .progress = 40};
  terminal->reportProgram(status);
  QTRY_COMPARE(bar->value(), 40);
  QVERIFY(!bar->isHidden());
  QCOMPARE(taskbar(), std::optional(0.4));

  // The progress sequence of ConEmu has priority while it is there.
  ghostty_action_s action = {};
  action.tag = GHOSTTY_ACTION_PROGRESS_REPORT;
  action.action.progress_report = {.state = GHOSTTY_PROGRESS_STATE_SET,
                                   .progress = 70};
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCOMPARE(bar->value(), 70);
  status.progress = 50;
  terminal->reportProgram(status);
  QTRY_COMPARE(terminal->programStatus()->progress, std::optional(50));
  QCOMPARE(bar->value(), 70);
  action.action.progress_report = {.state = GHOSTTY_PROGRESS_STATE_REMOVE,
                                   .progress = -1};
  QVERIFY(terminal->handleAction(action).value_or(false));
  QCOMPARE(bar->value(), 50);
  QVERIFY(!bar->isHidden());

  QVERIFY(changeConfig(terminal, "progress-style = false\n"));
  QVERIFY(bar->isHidden());
  QCOMPARE(taskbar(), std::nullopt);
  QVERIFY(changeConfig(terminal, "progress-style = true\n"));
  QVERIFY(!bar->isHidden());

  terminal->reportProgram({.state = GHOSTTY_PROGRAM_STATE_DONE});
  QTRY_VERIFY(bar->isHidden());
  QCOMPARE(taskbar(), std::nullopt);
}

void TabsTest::showsStatusOnEmbeddedTab() {
  auto app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
  QVERIFY(app->initialize());
  QMainWindow host;
  auto* tabs = new EmbeddedTabs(std::move(app), &host);
  host.setCentralWidget(tabs);
  auto* terminal = tabs->findChild<TerminalWidget*>();
  tabs->openTab(QString());
  QCOMPARE(tabs->currentIndex(), 1);
  QVERIFY(tabs->tabIcon(0).isNull());

  terminal->reportProgram({.state = GHOSTTY_PROGRAM_STATE_BLOCKED,
                           .message = QStringLiteral("Run <b>make</b>?")});
  QTRY_VERIFY(!tabs->tabIcon(0).isNull());
  QVERIFY(tabs->tabToolTip(0).contains(QStringLiteral("Waiting for Input")));
  // A new title keeps the status.
  terminal->setTitle(QStringLiteral("a title"));
  QVERIFY(tabs->tabToolTip(0).contains(QStringLiteral("a title")));
  QVERIFY(tabs->tabToolTip(0).contains(QStringLiteral("Waiting for Input")));

  // Qt must not read the texts of a program as HTML.
  terminal->setTitle(QStringLiteral("<b>title</b>"));
  QVERIFY(tabs->tabToolTip(0).contains(QStringLiteral("&lt;b&gt;title")));
  QVERIFY(tabs->tabToolTip(0).contains(QStringLiteral("&lt;b&gt;make")));
  terminal->setTitle(QStringLiteral("a title"));

  terminal->reportProgram({.state = GHOSTTY_PROGRAM_STATE_CLEAR});
  QTRY_VERIFY(tabs->tabIcon(0).isNull());
  QCOMPARE(tabs->tabToolTip(0), QStringLiteral("a title"));
}

void TabsTest::opensHomeInsteadOfDeletedDirectory() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty, nullptr, {.directory = directory.path()});
  window.show();
  const TerminalWidget* terminal = window.currentTab()->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto inherited = [terminal] {
    return qhostty::TerminalStart::inheriting(terminal,
                                              GHOSTTY_SURFACE_CONTEXT_TAB)
        .directory;
  };
  QTRY_COMPARE(inherited(), directory.path());
  QVERIFY(directory.remove());
  QCOMPARE(inherited(), QDir::homePath());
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

  QVERIFY(applyConfig(&window, "window-new-tab-position = end\n"));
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

  QVERIFY(applyConfig(&window, "window-close-tab-focus = left\n"));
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
  constexpr auto lastUsedOrder = GhosttyApp::Preference::LastUsedTabOrder;
  GhosttyApp ghostty;
  const auto restore =
      qScopeGuard([&] { ghostty.setEnabled(lastUsedOrder, false); });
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
  QVERIFY(!ghostty.isEnabled(lastUsedOrder));
  tabBar->setCurrentIndex(0);
  ctrlTab();
  QCOMPARE(tabBar->currentIndex(), 1);
  releaseCtrl();

  ghostty.setEnabled(lastUsedOrder, true);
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

void TabsTest::keepsAmpersandInTitle() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* tabBar = window.findChild<TabBar*>();
  const QString title = QStringLiteral("a & b");
  window.currentTab()->setTitleOverride(title);
  // Qt takes one "&" as the mark of a shortcut.
  QCOMPARE(tabBar->tabText(0), QStringLiteral("a && b"));
  QCOMPARE(tabBar->title(0), title);
  QCOMPARE(tabBar->tabToolTip(0), title);
}

void TabsTest::putsEmbeddedTabAtEnd() {
  const ConfigHome home("window-new-tab-position = end\n");
  QVERIFY(home.isValid());
  auto app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
  QVERIFY(app->initialize());
  QMainWindow host;
  auto* tabs = new EmbeddedTabs(std::move(app), &host);
  host.setCentralWidget(tabs);
  tabs->openTab(QString());
  tabs->openTab(QString());
  tabs->setCurrentIndex(0);
  tabs->openTab(QString());
  QCOMPARE(tabs->count(), 4);
  QCOMPARE(tabs->currentIndex(), 3);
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
    auto* edit = new QLineEdit(&host);
    host.setCentralWidget(edit);
    edit->setFocus();
    auto* tabs = new EmbeddedTabs(std::move(app), &host);
    // The host can find the terminal, but keeps the focus.
    QCOMPARE(tabs->focusWidget(), tabs->findChild<TerminalWidget*>());
    // The window of the host cannot show a terminal with another format.
    QCOMPARE(tabs->findChild<TerminalWidget*>()->format(),
             QSurfaceFormat::defaultFormat());
    QCOMPARE(host.focusWidget(), edit);
    host.setCentralWidget(tabs);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->foregroundPid(), -1);
    QCOMPARE(tabs->shellPid(), 0);
    tabs->showShell(directory.path());
    QCOMPARE(tabs->workingDirectory(), directory.path());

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
    const auto splits = tabs->currentWidget()->findChildren<TerminalWidget*>();
    QCOMPARE(splits.size(), 2);

    QSignalSpy titles(tabs, &EmbeddedTabs::currentTitleChanged);
    qobject_cast<TerminalTab*>(tabs->currentWidget())
        ->activeTerminal()
        ->setTitle(QStringLiteral("a title"));
    QVERIFY(!titles.isEmpty());
    QCOMPARE(tabs->currentTitle(), QStringLiteral("a title"));
    QCOMPARE(titles.last().first().toString(), QStringLiteral("a title"));

    // Each terminal has the monitors that the host wants, also a later one.
    using Event = Notifications::Event;
    QSignalSpy activity(tabs, &EmbeddedTabs::activityDetected);
    QSignalSpy silence(tabs, &EmbeddedTabs::silenceDetected);
    QVERIFY(!tabs->forwardAlert(Event::Activity));
    tabs->setMonitored(Event::Activity, true);
    QVERIFY(tabs->forwardAlert(Event::Activity));
    QVERIFY(!tabs->forwardAlert(Event::Silence));
    QCOMPARE(activity.size(), 1);
    QCOMPARE(silence.size(), 0);
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    const auto monitored = tabs->findChildren<TerminalWidget*>();
    QCOMPARE(monitored.size(), 4);
    for (const TerminalWidget* terminal : monitored) {
      QVERIFY(terminal->outputMonitor()->isActivityEnabled());
      QVERIFY(!terminal->outputMonitor()->isSilenceEnabled());
    }
    tabs->setMonitored(Event::Activity, false);
    QVERIFY(!first->outputMonitor()->isActivityEnabled());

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

void TabsTest::sharesTabActions() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  FakeHost host;
  TabSet set(&ghostty, &host, nullptr);
  for (int added = 0; added < 4; ++added) {
    host.all.append(new TerminalTab(&ghostty));
    set.attach(host.all.constLast());
  }
  const QList<TerminalTab*> tabs = host.all;
  const auto perform = [&set](TerminalTab* tab, ghostty_action_tag_e tag,
                              int value = 0) {
    ghostty_action_s action = {};
    action.tag = tag;
    if (tag == GHOSTTY_ACTION_GOTO_TAB) {
      action.action.goto_tab = static_cast<ghostty_action_goto_tab_e>(value);
    } else if (tag == GHOSTTY_ACTION_MOVE_TAB) {
      action.action.move_tab.amount = value;
    } else if (tag == GHOSTTY_ACTION_CLOSE_TAB) {
      action.action.close_tab_mode =
          static_cast<ghostty_action_close_tab_mode_e>(value);
    }
    return set.handleAction(tab == nullptr ? nullptr : tab->activeTerminal(),
                            action);
  };

  const auto goTo = [&](int value) {
    return perform(nullptr, GHOSTTY_ACTION_GOTO_TAB, value).value();
  };
  QVERIFY(goTo(GHOSTTY_GOTO_TAB_PREVIOUS));
  QCOMPARE(host.current, 3);
  QVERIFY(!goTo(GHOSTTY_GOTO_TAB_LAST));
  QVERIFY(goTo(GHOSTTY_GOTO_TAB_NEXT));
  QCOMPARE(host.current, 0);
  QVERIFY(goTo(2));
  QCOMPARE(host.current, 1);
  QVERIFY(!goTo(0));
  QVERIFY(goTo(9));
  QCOMPARE(host.current, 3);

  QCOMPARE(perform(tabs.at(0), GHOSTTY_ACTION_MOVE_TAB, -1),
           std::optional(true));
  QCOMPARE(host.all.constLast(), tabs.at(0));
  QCOMPARE(perform(tabs.at(0), GHOSTTY_ACTION_MOVE_TAB, 1),
           std::optional(true));
  QCOMPARE(host.all, tabs);

  QCOMPARE(perform(tabs.at(2), GHOSTTY_ACTION_PRESENT_TERMINAL),
           std::optional(true));
  QCOMPARE(host.current, 2);
  QCOMPARE(host.presented, 1);
  QCOMPARE(perform(tabs.at(2), GHOSTTY_ACTION_TOGGLE_FULLSCREEN), std::nullopt);

  QCOMPARE(perform(tabs.at(1), GHOSTTY_ACTION_NEW_TAB), std::optional(true));
  QCOMPARE(host.contexts, {GHOSTTY_SURFACE_CONTEXT_TAB});
  emit tabs.at(1)->newTabRequested(tabs.at(1)->activeTerminal());
  QCOMPARE(host.moved, tabs.at(1)->activeTerminal());

  tabs.at(1)->setTitleOverride(QStringLiteral("a title"));
  QCOMPARE(host.titles, {QStringLiteral("1:a title")});
  set.detach(tabs.at(1));
  tabs.at(1)->setTitleOverride(QStringLiteral("another title"));
  QCOMPARE(host.titles.size(), 1);

  QVERIFY(perform(tabs.at(3), GHOSTTY_ACTION_CLOSE_TAB,
                  GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT)
              .value());
  QCOMPARE(host.all, tabs);
  QVERIFY(perform(tabs.at(1), GHOSTTY_ACTION_CLOSE_TAB,
                  GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT)
              .value());
  QCOMPARE(host.all, tabs.first(2));
  QVERIFY(perform(tabs.at(1), GHOSTTY_ACTION_CLOSE_TAB,
                  GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER)
              .value());
  QCOMPARE(host.all, {tabs.at(1)});
  QCOMPARE(host.emptied, 0);
  QVERIFY(perform(tabs.at(1), GHOSTTY_ACTION_CLOSE_TAB,
                  GHOSTTY_ACTION_CLOSE_TAB_MODE_THIS)
              .value());
  QVERIFY(host.all.isEmpty());
  QCOMPARE(host.emptied, 1);
}

void TabsTest::asksOnceForEmbeddedTabs() {
  const ConfigHome home("confirm-close-surface = always\n");
  QVERIFY(home.isValid());
  auto app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
  QVERIFY(app->initialize());
  QMainWindow host;
  auto* tabs = new EmbeddedTabs(std::move(app), &host);
  host.setCentralWidget(tabs);
  host.show();
  const auto current = [tabs] {
    return qobject_cast<TerminalTab*>(tabs->currentWidget())->activeTerminal();
  };
  if (!QTest::qWaitFor([&] { return current()->surface() != nullptr; }, 1000)) {
    QSKIP("No OpenGL context for a surface");
  }
  for (int added = 0; added < 2; ++added) {
    tabs->openInheritedTab();
    QTRY_VERIFY(current()->hasRunningProcess());
  }

  QStringList titles;
  const auto closeOthers = [&](QMessageBox::StandardButton answer) {
    answerNextQuestion(answer, [&titles](const QMessageBox& box) {
      titles.append(box.windowTitle());
    });
    ghostty_action_s action = {};
    action.tag = GHOSTTY_ACTION_CLOSE_TAB;
    action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER;
    return tabs->handleAction(current(), action);
  };
  QCOMPARE(closeOthers(QMessageBox::Cancel), std::optional(true));
  QCOMPARE(titles, {QStringLiteral("Close tabs?")});
  QCOMPARE(tabs->count(), 3);
  QCOMPARE(closeOthers(QMessageBox::Close), std::optional(true));
  QCOMPARE(titles.size(), 2);
  QCOMPARE(tabs->count(), 1);
}

void TabsTest::opensPresets() {
  QTemporaryDir directory;
  const QList<qhostty::Preset> presets{
      {QStringLiteral("server"), QStringLiteral("sleep 60"), directory.path(),
       qhostty::TabColorRole::Link,
       QKeySequence(Qt::ControlModifier | Qt::Key_F7)},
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

  // From the command line. The options have priority over the preset.
  const auto activate = [&ghostty](const QStringList& options) {
    return ghostty.activate(
        QStringList{QStringLiteral("qhostty"), QStringLiteral("+new-window"),
                    QStringLiteral("--preset=server")} +
            options,
        QDir::currentPath());
  };
  const std::unique_ptr<MainWindow> preset(activate({}));
  QVERIFY(preset != nullptr);
  const TerminalWidget* terminal = preset->currentTab()->activeTerminal();
  QCOMPARE(terminal->startCommand(), QStringLiteral("sleep 60"));
  QCOMPARE(terminal->workingDirectory(), directory.path());
  QCOMPARE(preset->currentTab()->colorRole(), qhostty::TabColorRole::Link);
  const std::unique_ptr<MainWindow> changed(
      activate({QStringLiteral("--working-directory=/"), QStringLiteral("-e"),
                QStringLiteral("cat")}));
  QVERIFY(changed != nullptr);
  terminal = changed->currentTab()->activeTerminal();
  QCOMPARE(terminal->startCommand(), QStringLiteral("'cat'"));
  QCOMPARE(terminal->workingDirectory(), QStringLiteral("/"));
  QVERIFY(ghostty.activate(
              {QStringLiteral("qhostty"), QStringLiteral("+new-window"),
               QStringLiteral("--preset=none")},
              QDir::currentPath()) == nullptr);

  // In a container, the command and the folder are those of the container.
  qhostty::Preset inContainer = presets.first();
  inContainer.container =
      qhostty::Container::fromId(QStringLiteral("podman/podman/web"));
  inContainer.user = QStringLiteral("me");
  QVERIFY(qhostty::savePresets({inContainer}));
  QCOMPARE(qhostty::loadPresets(), {inContainer});
  qhostty::TerminalStart start = qhostty::presetStart(inContainer);
  QVERIFY(start.directory.isEmpty());
  QVERIFY(start.command.contains(QStringLiteral("--user='me' web")));
  QVERIFY(start.command.contains(directory.path()));
  const std::unique_ptr<MainWindow> entered(
      activate({QStringLiteral("-e"), QStringLiteral("cat")}));
  QVERIFY(entered != nullptr);
  terminal = entered->currentTab()->activeTerminal();
  QVERIFY(terminal->startCommand().startsWith(QStringLiteral("podman exec")));
  QVERIFY(terminal->startCommand().contains(QStringLiteral("cat")));
  inContainer.container =
      qhostty::Container::fromId(QStringLiteral("toolbox/podman/web"));
  start = qhostty::presetStart(inContainer);
  QCOMPARE(start.directory, directory.path());
  QCOMPARE(start.command,
           QStringLiteral("toolbox run --container web sh -c 'sleep 60'"));

  // The editor keeps a container that does not run.
  {
    const qhostty::PresetDialog dialog({inContainer, presets.at(1)});
    const auto* user =
        dialog.findChild<QLineEdit*>(QStringLiteral("qhostty-preset-user"));
    auto* container = dialog.findChild<QComboBox*>(
        QStringLiteral("qhostty-preset-container"));
    QCOMPARE(container->currentText(), QStringLiteral("Toolbox: web"));
    QVERIFY(!user->isEnabled());
    container->setCurrentIndex(0);
    QVERIFY(!dialog.presets().first().container);
    QCOMPARE(dialog.presets().at(1), presets.at(1));
  }
  QVERIFY(qhostty::savePresets(presets));

  // The shortcut works while a terminal has the focus.
  const auto shortcuts = window.findChildren<QShortcut*>(
      QStringLiteral("qhostty-preset-shortcut"));
  QCOMPARE(shortcuts.size(), 1);
  QCOMPARE(shortcuts.first()->key(), presets.first().shortcut);
  window.show();
  window.activateWindow();
  if (QTest::qWaitForWindowActive(&window)) {
    QTest::keyClick(window.currentTab()->activeTerminal(), Qt::Key_F7,
                    Qt::ControlModifier);
    QCOMPARE(
        window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"))->count(), 3);
  }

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

  // Two presets cannot have the same shortcut, and keys that type text are
  // not shortcuts.
  auto* list = dialog.findChild<QListWidget*>();
  auto* shortcut = dialog.findChild<QKeySequenceEdit*>(
      QStringLiteral("qhostty-preset-shortcut"));
  list->setCurrentRow(1);
  QVERIFY(shortcut->keySequence().isEmpty());
  shortcut->setKeySequence(presets.first().shortcut);
  QCOMPARE(dialog.presets().at(1).shortcut, presets.first().shortcut);
  QVERIFY(dialog.presets().first().shortcut.isEmpty());
  shortcut->setKeySequence(QKeySequence(Qt::Key_A));
  QVERIFY(dialog.presets().at(1).shortcut.isEmpty());
  QVERIFY(
      !qhostty::isPresetShortcut(QKeySequence(Qt::ShiftModifier | Qt::Key_A)));
  QVERIFY(qhostty::savePresets({}));
}

void TabsTest::sharesInput() {
  using Scope = TerminalTab::InputScope;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalTab* tab = window.currentTab();
  TerminalWidget* first = tab->activeTerminal();
  TerminalWidget* second = tab->newSplit(first, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  const auto marked = [](const TerminalWidget* terminal) {
    return !terminal->findChild<QLabel*>(QStringLiteral("qhostty-input"))
                ->isHidden();
  };
  QVERIFY(TabSet::inputPeers(first).isEmpty());
  QVERIFY(!marked(second));

  const QList<QAction*> scopes =
      first->findChild<QMenu*>(QStringLiteral("qhostty-context-input-menu"))
          ->actions();
  QCOMPARE(scopes.size(), 3);
  scopes.at(1)->trigger();
  QCOMPARE(tab->inputScope(), Scope::Tab);
  QCOMPARE(TabSet::inputPeers(first), QList<TerminalWidget*>{second});
  QVERIFY(marked(first) && marked(second));
  TerminalWidget* third = tab->newSplit(second, GHOSTTY_SPLIT_DIRECTION_DOWN);
  QVERIFY(marked(third));
  QCOMPARE(TabSet::inputPeers(third).size(), 2);

  window.addTab();
  QVERIFY(TabSet::inputPeers(window.currentTab()->activeTerminal()).isEmpty());
  TabSet::setInputScope(tab, Scope::Window);
  QCOMPARE(TabSet::inputPeers(first).size(), 3);
  window.addTab();
  QCOMPARE(TabSet::inputPeers(first).size(), 4);
  TabSet::setInputScope(tab, Scope::Terminal);
  QVERIFY(TabSet::inputPeers(first).isEmpty());
  QVERIFY(!marked(first));
}

void TabsTest::typesInAllTabs() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const qhostty::TerminalStart cat{.command = QStringLiteral("cat")};
  MainWindow window(&ghostty, nullptr, cat);
  window.show();
  TerminalWidget* first = window.currentTab()->activeTerminal();
  if (first->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  window.addTab(cat);
  TerminalWidget* second = window.currentTab()->activeTerminal();
  QTRY_VERIFY(second->surface() != nullptr);
  const auto type = [first](int code, quint32 scanCode, const QString& text,
                            Qt::KeyboardModifiers modifiers = {}) {
    QKeyEvent press(QEvent::KeyPress, code, modifiers, scanCode, 0, 0, text);
    QCoreApplication::sendEvent(first, &press);
    QKeyEvent release(QEvent::KeyRelease, code, modifiers, scanCode, 0, 0,
                      text);
    QCoreApplication::sendEvent(first, &release);
  };
  const auto shows = [](const TerminalWidget* terminal, const QString& text) {
    return qhostty::viewportText(terminal->surface()).contains(text);
  };
  type(Qt::Key_J, 44, QStringLiteral("j"));
  QTRY_VERIFY(shows(first, QStringLiteral("j")));
  QVERIFY(!shows(second, QStringLiteral("j")));

  TabSet::setInputScope(window.currentTab(), TerminalTab::InputScope::Window);
  type(Qt::Key_K, 45, QStringLiteral("k"));
  QTRY_VERIFY(shows(first, QStringLiteral("jk")));
  QTRY_VERIFY(shows(second, QStringLiteral("k")));

  // This is a shortcut only while text is selected.
  type(Qt::Key_Left, 113, {}, Qt::ShiftModifier);
  QTRY_VERIFY(shows(first, QStringLiteral("jk^[[1;2D")));
  QTRY_VERIFY(shows(second, QStringLiteral("k^[[1;2D")));
  first->runBindingAction(QStringLiteral("select_all"));
  type(Qt::Key_Left, 113, {}, Qt::ShiftModifier);

  QGuiApplication::clipboard()->setText(QStringLiteral("pasted"));
  first->runBindingAction(QStringLiteral("paste_from_clipboard"));
  QTRY_VERIFY(shows(first, QStringLiteral("jk^[[1;2Dpasted")));
  QTRY_VERIFY(shows(second, QStringLiteral("k^[[1;2Dpasted")));

  // The answer to the paste question is for all terminals.
  const auto questions = [](const TerminalWidget* terminal) {
    return terminal->findChildren<QMessageBox*>().size();
  };
  QGuiApplication::clipboard()->setText(QStringLiteral("one\ntwo\n"));
  first->runBindingAction(QStringLiteral("paste_from_clipboard"));
  QTRY_COMPARE(questions(first), 1);
  QCOMPARE(questions(second), 0);
  first->findChild<QMessageBox*>()->button(QMessageBox::Yes)->click();
  QTRY_VERIFY(shows(second, QStringLiteral("two")));
  QCOMPARE(questions(second), 0);

  // The window can close before the answered question is deleted.
  QTRY_COMPARE(questions(first), 0);
  first->runBindingAction(QStringLiteral("paste_from_clipboard"));
  QTRY_COMPARE(questions(first), 1);
  first->findChild<QMessageBox*>()->button(QMessageBox::Yes)->click();
}

void TabsTest::restoresLayouts() {
  using qhostty::Layout;
  const auto restore = qScopeGuard([before = qhostty::loadLayouts()] {
    (void)qhostty::saveLayouts(before);
  });
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  const QTemporaryDir directory;
  const QString folder = QFileInfo(directory.path()).canonicalFilePath();
  window.addTab({.directory = folder, .command = QStringLiteral("top -d 5")});
  TerminalTab* tab = window.currentTab();
  tab->setColorRole(qhostty::tabColorRoles().constFirst());
  tab->newSplit(tab->activeTerminal(), GHOSTTY_SPLIT_DIRECTION_DOWN);
  QCOMPARE(tab->layoutCommands(), QStringList{QStringLiteral("top -d 5")});

  const QList<Layout> layouts{
      {QStringLiteral("a"), tab->saveLayout(TerminalTab::Commands::Save)},
      {QStringLiteral("b"), tab->saveLayout(TerminalTab::Commands::Omit)}};
  QVERIFY(qhostty::saveLayouts(layouts));
  QCOMPARE(qhostty::loadLayouts(), layouts);

  window.openTab(qhostty::loadLayouts().constFirst().tab);
  QVERIFY(window.currentTab() != tab);
  QCOMPARE(window.currentTab()->terminals().size(), 2);
  QCOMPARE(window.currentTab()->colorRole(), tab->colorRole());
  const TerminalWidget* first = window.currentTab()->terminals().constFirst();
  QCOMPARE(first->currentDirectory(), folder);
  QCOMPARE(first->startCommand(), QStringLiteral("top -d 5"));

  window.openTab(layouts.constLast().tab);
  QVERIFY(window.currentTab()->layoutCommands().isEmpty());
}

void TabsTest::colorsTabsByRules() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  // Runs a program that is called ssh.
  MainWindow window(
      &ghostty, nullptr,
      {.command = QStringLiteral("bash -c 'sleep 1; exec -a ssh sleep 30'")});
  window.show();
  const TerminalTab* tab = window.currentTab();
  if (tab->activeTerminal()->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto clear = qScopeGuard(
      [&ghostty] { static_cast<void>(ghostty.tabColorRules()->save({})); });
  QVERIFY(ghostty.tabColorRules()->save(
      {{qhostty::TabColorRule::Kind::Host, QStringLiteral("30"),
        qhostty::TabColorRole::Negative}}));
  QCOMPARE(tab->colorRole(), qhostty::TabColorRole::None);
  QTRY_COMPARE(tab->colorRole(), qhostty::TabColorRole::Negative);
  QCOMPARE(tab->userColorRole(), qhostty::TabColorRole::None);
  QVERIFY(ghostty.tabColorRules()->save({}));
  QCOMPARE(tab->colorRole(), qhostty::TabColorRole::None);
}

void TabsTest::marksContainers() {
  constexpr auto preference = GhosttyApp::Preference::ContainerMarks;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  const auto restore =
      qScopeGuard([&] { ghostty.setEnabled(preference, true); });
  // A shell with the name of podman that runs the script "exec".
  QTemporaryDir directory;
  QVERIFY(QFile::link(QStringLiteral("/bin/sh"),
                      directory.filePath(QStringLiteral("podman"))));
  QFile script(directory.filePath(QStringLiteral("exec")));
  QVERIFY(script.open(QIODevice::WriteOnly));
  // Marks the start of a command.
  script.write("printf '\\033]133;C\\007'; read line; exit 0\n");
  script.close();
  MainWindow window(&ghostty, nullptr,
                    {.directory = directory.path(),
                     .command = QStringLiteral(
                         "sh -c './podman exec -it web sh; sleep 30'")});
  window.show();
  TerminalTab* tab = window.currentTab();
  TerminalWidget* terminal = tab->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  const auto* badge =
      terminal->findChild<QLabel*>(QStringLiteral("qhostty-container"));
  QTRY_COMPARE(badge->text(), QStringLiteral("Podman: web"));
  QVERIFY(tab->colorRole() != qhostty::TabColorRole::None);

  ghostty.setEnabled(preference, false);
  QVERIFY(badge->isHidden());
  QCOMPARE(tab->colorRole(), qhostty::TabColorRole::None);
  ghostty.setEnabled(preference, true);
  QVERIFY(!badge->isHidden());

  // The user leaves the container.
  terminal->writeInput(QStringLiteral("\r"));
  QTRY_VERIFY(badge->isHidden());
  QCOMPARE(tab->colorRole(), qhostty::TabColorRole::None);
}

void TabsTest::searchesAllTabs() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty, nullptr,
                    {.command = QStringLiteral(
                         "sh -c 'echo Needle one; seq 2000; exec sleep 30'")});
  window.show();
  TerminalWidget* first = window.currentTab()->activeTerminal();
  if (first->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  window.addTab(
      {.command = QStringLiteral("sh -c 'echo a needle; exec sleep 30'")});
  TerminalWidget* second = window.currentTab()->activeTerminal();
  QTRY_VERIFY(
      qhostty::viewportText(first->surface()).contains(QStringLiteral("2000")));
  QTRY_VERIFY(qhostty::viewportText(second->surface())
                  .contains(QStringLiteral("needle")));

  second->togglePopup(TerminalWidget::Popup::TabSearch);
  auto* popup = window.findChild<TabSearch*>();
  QVERIFY(popup != nullptr);
  auto* list = popup->findChild<QTreeWidget*>();
  auto* search = popup->findChild<QLineEdit*>();
  search->setText(QStringLiteral("n"));
  QCOMPARE(list->topLevelItemCount(), 0);
  search->setText(QStringLiteral("NEEDLE"));
  QCOMPARE(list->topLevelItemCount(), 2);
  QCOMPARE(list->topLevelItem(0)->text(0), QStringLiteral("a needle"));
  QCOMPARE(list->topLevelItem(1)->text(0), QStringLiteral("Needle one"));

  QTest::keyClick(search, Qt::Key_Down);
  QTest::keyClick(search, Qt::Key_Return);
  QCOMPARE(window.currentTab()->activeTerminal(), first);
  QTRY_VERIFY(qhostty::viewportText(first->surface())
                  .startsWith(QStringLiteral("Needle one")));
}

void TabsTest::sendsDroppedFiles() {
  QTemporaryDir directory;
  const auto write = [&directory](const char* name, const QByteArray& text) {
    QFile file(directory.filePath(QString::fromLatin1(name)));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
    file.setPermissions(file.permissions() | QFile::ExeOwner);
  };
  // A shell with the name of ssh that runs the script "host".
  QVERIFY(QFile::link(QStringLiteral("/bin/sh"),
                      directory.filePath(QStringLiteral("ssh"))));
  write("host", "printf '\\033]0;me@host: ~/in box\\007'; read line; exit 0\n");
  write("scp",
        "#!/bin/sh\nfor last; do :; done; echo \"$last\" > ${0%scp}target\n"
        "test \"$last\" = 'host:in box/'\n");
  const QByteArray path = qgetenv("PATH");
  const auto restore = qScopeGuard([&path] { qputenv("PATH", path); });
  qputenv("PATH", directory.path().toLocal8Bit() + ':' + path);

  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty, nullptr,
                    {.directory = directory.path(),
                     .command = QStringLiteral("sh -c './ssh host; exit'")});
  window.show();
  TerminalTab* tab = window.currentTab();
  TerminalWidget* terminal = tab->activeTerminal();
  if (terminal->surface() == nullptr) {
    QSKIP("No OpenGL context for a surface");
  }
  QTRY_COMPARE(terminal->title(), QStringLiteral("me@host: ~/in box"));

  QMimeData mime;
  mime.setUrls(
      {QUrl::fromLocalFile(directory.filePath(QStringLiteral("scp")))});
  const auto openDialog = [&]() -> QInputDialog* {
    // Qt sends a drop only to the widget that accepted the drag.
    QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, &mime, Qt::LeftButton,
                          Qt::NoModifier);
    QCoreApplication::sendEvent(terminal, &enter);
    QDropEvent drop(QPointF(5, 5), Qt::CopyAction, &mime, Qt::LeftButton,
                    Qt::NoModifier);
    QCoreApplication::sendEvent(terminal, &drop);
    for (QMenu* menu : terminal->findChildren<QMenu*>()) {
      for (QAction* action : menu->actions()) {
        if (action->text() == QStringLiteral("Send to host…")) {
          action->trigger();
          menu->close();
          return terminal->findChild<QInputDialog*>();
        }
      }
    }
    return nullptr;
  };
  QPointer<QInputDialog> dialog = openDialog();
  QVERIFY(dialog != nullptr);
  QCOMPARE(dialog->textValue(), QStringLiteral("~/in box"));
  dialog->accept();
  QCOMPARE(tab->terminals().size(), 2);
  // The split closes after the copy.
  QTRY_COMPARE_WITH_TIMEOUT(tab->terminals().size(), 1, 10000);
  QFile target(directory.filePath(QStringLiteral("target")));
  QVERIFY(target.open(QIODevice::ReadOnly));
  QCOMPARE(target.readAll(), QByteArray("host:in box/\n"));

  // After an error, it stays open.
  QTRY_VERIFY(dialog == nullptr);
  dialog = openDialog();
  QVERIFY(dialog != nullptr);
  dialog->setTextValue({});
  dialog->accept();
  QCOMPARE(tab->terminals().size(), 2);
  const auto* status = tab->terminals().constLast()->findChild<QLabel*>(
      QStringLiteral("qhostty-status"));
  QTRY_VERIFY(status->text().contains(u'1'));
  QCOMPARE(tab->terminals().size(), 2);
}

void TabsTest::keepsHostWindow() {
  QMainWindow host;
  host.setCentralWidget(new QWidget());
  host.show();
  QVERIFY(QTest::qWaitForWindowExposed(&host));
  const QPointer<QWindow> window = host.windowHandle();

  auto* dock = new QDockWidget(&host);
  auto* tabs = addDockedTabs(&host, dock);
  QVERIFY(tabs != nullptr);
  tabs->openTab(QString());
  QCoreApplication::processEvents();
  QVERIFY(window != nullptr);
  QCOMPARE(host.windowHandle(), window);
  QVERIFY(window->isVisible());

  for (const bool floating : {true, false}) {
    dock->setFloating(floating);
    QCoreApplication::processEvents();
    QCOMPARE(dock->isFloating(), floating);
    QVERIFY(tabs->currentWidget()->isVisible());
    QCOMPARE(host.windowHandle(), window);
  }
}

void TabsTest::preparesHiddenHost() {
  if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
    QSKIP("The platform has no OpenGL widgets");
  }
  ghostty_config_t config = configFromText(transparentConfig);
  QMainWindow host;
  host.setAttribute(Qt::WA_TranslucentBackground);
  host.winId();
  auto app = std::make_shared<GhosttyApp>(nullptr, GhosttyApp::Mode::Embedded);
  QVERIFY(app->initialize());
  auto* tabs = new EmbeddedTabs(std::move(app), &host);
  host.setCentralWidget(tabs);
  tabs->findChild<PanelBackground*>()->applyConfig(config);
  ghostty_config_free(config);
  QVERIFY(tabs->hasBlur());
  QTRY_VERIFY(!tabs->hasNativeTabs());

  // The window stays the same from the time when the host shows it.
  host.show();
  const QPointer<QWindow> window = host.windowHandle();
  QVERIFY(QTest::qWaitForWindowExposed(&host));
  QCoreApplication::processEvents();
  QVERIFY(window != nullptr);
  QCOMPARE(host.windowHandle(), window);
}

void TabsTest::preparesHostBeforeItAppears() {
  if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
    QSKIP("The platform has no OpenGL widgets");
  }
  QMainWindow host;
  auto* dock = new QDockWidget(&host);
  auto* panel = new LazyPanel(dock);
  dock->setWidget(panel);
  host.addDockWidget(Qt::BottomDockWidgetArea, dock);

  host.show();
  QVERIFY(panel->tabs != nullptr);
  QVERIFY(!panel->tabs->hasNativeTabs());
  const QPointer<QWindow> window = host.windowHandle();
  QVERIFY(window != nullptr);
  QVERIFY(window->requestedFormat().hasAlpha());
  QVERIFY(QTest::qWaitForWindowExposed(&host));
  QCoreApplication::processEvents();
  QCOMPARE(host.windowHandle(), window);
  QCOMPARE(panel->shown, 1);
}

void TabsTest::makesHostTransparent() {
  if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
    QSKIP("The platform has no OpenGL widgets");
  }
  QMainWindow host;
  host.setCentralWidget(new QWidget());
  host.show();
  QVERIFY(QTest::qWaitForWindowExposed(&host));

  auto* dock = new QDockWidget(&host);
  auto* tabs = addDockedTabs(&host, dock);
  QVERIFY(tabs != nullptr);
  auto* background = tabs->findChild<PanelBackground*>();
  QVERIFY(background != nullptr);
  QCoreApplication::processEvents();
  QVERIFY(tabs->hasNativeTabs());
  QVERIFY(!host.windowHandle()->requestedFormat().hasAlpha());

  ghostty_config_t config = configFromText(transparentConfig);
  background->applyConfig(config);
  ghostty_config_free(config);

  QTRY_VERIFY(!tabs->hasNativeTabs());
  QVERIFY(host.windowHandle()->requestedFormat().hasAlpha());
  QVERIFY(host.isVisible());
  QVERIFY(!host.testAttribute(Qt::WA_NoSystemBackground));
  tabs->openTab(QString());
  QCOMPARE(tabs->count(), 2);
  QVERIFY(!tabs->hasNativeTabs());

  dock->setFloating(true);
  QTRY_VERIFY(dock->windowHandle() != nullptr);
  QVERIFY(dock->windowHandle()->requestedFormat().hasAlpha());
}

void TabsTest::findsInputPeers() {
  using Scope = TerminalTab::InputScope;
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  FakeHost host;
  FakeHost otherHost;
  TabSet set(&ghostty, &host, nullptr);
  TabSet otherSet(&ghostty, &otherHost, nullptr);
  const auto add = [&ghostty](FakeHost& to, TabSet& tabs) {
    to.all.append(new TerminalTab(&ghostty));
    tabs.attach(to.all.constLast());
    return to.all.constLast();
  };
  const auto move = [](TerminalTab* tab, FakeHost& from, TabSet& fromSet,
                       FakeHost& to, TabSet& toSet) {
    from.all.removeOne(tab);
    fromSet.detach(tab);
    to.all.append(tab);
    toSet.attach(tab);
  };
  using Peers = QList<TerminalWidget*>;
  TerminalTab* tab = add(host, set);
  TerminalTab* second = add(host, set);
  TerminalTab* other = add(otherHost, otherSet);
  TerminalWidget* left = tab->activeTerminal();
  TerminalWidget* right = tab->newSplit(left, GHOSTTY_SPLIT_DIRECTION_RIGHT);
  QCOMPARE(TabSet::inputPeers(left), Peers());

  TabSet::setInputScope(tab, Scope::Tab);
  QCOMPARE(TabSet::inputPeers(left), Peers{right});
  QCOMPARE(TabSet::inputPeers(right), Peers{left});
  QCOMPARE(TabSet::inputPeers(second->activeTerminal()), Peers());

  TabSet::setInputScope(second, Scope::Window);
  TerminalTab* added = add(host, set);
  QCOMPARE(TabSet::inputPeers(left),
           (Peers{right, second->activeTerminal(), added->activeTerminal()}));
  QCOMPARE(TabSet::inputPeers(other->activeTerminal()), Peers());

  // The scope for all tabs stays with the window.
  move(added, host, set, otherHost, otherSet);
  QCOMPARE(added->inputScope(), Scope::Terminal);
  QCOMPARE(TabSet::inputPeers(left), (Peers{right, second->activeTerminal()}));
  TabSet::setInputScope(other, Scope::Tab);
  move(other, otherHost, otherSet, host, set);
  QCOMPARE(other->inputScope(), Scope::Window);

  // The end of the scope in one tab ends it in all tabs.
  TabSet::setInputScope(tab, Scope::Tab);
  QCOMPARE(TabSet::inputPeers(left), Peers{right});
  QCOMPARE(second->inputScope(), Scope::Terminal);
  QCOMPARE(other->inputScope(), Scope::Terminal);

  // The scope of a tab moves with it.
  move(tab, host, set, otherHost, otherSet);
  QCOMPARE(tab->inputScope(), Scope::Tab);
  QCOMPARE(TabSet::inputPeers(left), Peers{right});
}

QHOSTTY_TEST_MAIN(TabsTest)
#include "tst_Tabs.moc"
