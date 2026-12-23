#include "ClipboardPreview.h"
#include "CommandPalette.h"
#include "DesktopColors.h"
#include "DropText.h"
#include "EmbeddedTabs.h"
#include "FileDrop.h"
#include "GhosttyApp.h"
#include "GlobalShortcuts.h"
#include "InputCoordinates.h"
#include "InspectorWindow.h"
#include "LauncherProgress.h"
#include "MainWindow.h"
#include "OpenWith.h"
#include "PresetDialog.h"
#include "QuickTerminal.h"
#include "SearchBar.h"
#include "TabColors.h"
#include "TabOverview.h"
#include "TerminalOverlays.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QPalette>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QUrl>
#include <QWheelEvent>
#include <QtTest>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>

namespace {
struct EnumeratedBinding {
  int count = 0;
  ghostty_input_trigger_s trigger{};
  QString action;
};

bool captureGlobalBinding(void* userdata,
                          ghostty_input_trigger_s trigger,
                          const char* action,
                          uintptr_t actionLength) {
  auto* result = static_cast<EnumeratedBinding*>(userdata);
  ++result->count;
  result->trigger = trigger;
  result->action =
      QString::fromUtf8(action, static_cast<qsizetype>(actionLength));
  return true;
}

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

ghostty_config_t configFromText(const QByteArray& contents) {
  QTemporaryFile file;
  if (!file.open() || file.write(contents) != contents.size() ||
      !file.flush()) {
    return nullptr;
  }

  ghostty_config_t config = ghostty_config_new();
  if (config == nullptr) {
    return nullptr;
  }
  const QByteArray path = file.fileName().toUtf8();
  ghostty_config_load_file(config, path.constData());
  ghostty_config_finalize(config);
  return config;
}
}  // namespace

class WindowActionsTest final : public QObject {
  Q_OBJECT

 private slots:
  void routesTabAndSplitActions();
  void endsZoomOnNavigation();
  void keepsZoomOnNavigationWhenConfigured();
  void colorsTabs();
  void showsTabOverview();
  void opensPresets();
  void embedsTabs();
  void restoresWindows();
  void movesSplitToNewTab();
  void sumsLauncherProgress();
  void handlesTabBarClicks();
  void stylesTabBar();
  void colorsTabsWithOutputAlerts();
  void routesTerminalStateActions();
  void calculatesQuickTerminalGeometry();
  void enumeratesGlobalBindings();
  void searches();
  void keepsExitStatus();
  void scalesScrolling();
  void switchesTabsByHorizontalScroll();
  void zoomsWithCtrlWheel();
  void keepsTabAsTerminalInput();
  void controlsTabBarVisibility();
  void routesWindowActions();
  void splitsSpaceEvenly();
  void buildsDropText();
  void changesToDroppedFolder();
  void takesColorsFromDesktop();
  void findsLocalPaths();
  void previewsClipboardText();
  void opensForwardedTabsAndWindows();
  void insertsNewTabs();
  void focusesTabAfterClose();
  void switchesTabsInLastUsedOrder();
};

void WindowActionsTest::focusesTabAfterClose() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  auto* stack = window.findChild<QStackedWidget*>();
  auto* tabBar = window.findChild<QTabBar*>(QStringLiteral("qhostty-tabs"));
  const auto closeTab = [&](int index) {
    auto* tab = qobject_cast<TerminalTab*>(stack->widget(index));
    ghostty_action_s action{};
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

void WindowActionsTest::insertsNewTabs() {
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

void WindowActionsTest::buildsDropText() {
  QCOMPARE(ghosttyShellEscape(QStringLiteral("a b'$(c)")),
           QStringLiteral("a\\ b\\'\\$\\(c\\)"));

  QMimeData files;
  files.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/my file")),
                 QUrl::fromLocalFile(QStringLiteral("/tmp/b"))});
  QCOMPARE(ghosttyDropText(files), QStringLiteral("/tmp/my\\ file /tmp/b"));

  QMimeData text;
  text.setText(QStringLiteral("echo hi"));
  QCOMPARE(ghosttyDropText(text), QStringLiteral("echo hi"));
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

  ghostty_action_s action{};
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

void WindowActionsTest::controlsTabBarVisibility() {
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

  ghostty_action_s action{};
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

void WindowActionsTest::keepsTabAsTerminalInput() {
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

void WindowActionsTest::searches() {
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

void WindowActionsTest::keepsExitStatus() {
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

void WindowActionsTest::scalesScrolling() {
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

void WindowActionsTest::zoomsWithCtrlWheel() {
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

void WindowActionsTest::previewsClipboardText() {
  using qhostty::clipboardPreview;
  QCOMPARE(clipboardPreview(QStringLiteral("ls -l\n\tä🙂")),
           QStringLiteral("ls -l\n\tä🙂"));
  QCOMPARE(clipboardPreview(QStringLiteral("a\x1b[0m\r\x7f")),
           QStringLiteral("a\u241b[0m\u240d\u2421"));
  QCOMPARE(clipboardPreview(QStringLiteral("a\u202eb\u200bc\u0085")),
           QStringLiteral("a<U+202E>b<U+200B>c<U+0085>"));

  QCOMPARE(clipboardPreview(QString(500, u'x')), QString(500, u'x'));
  const QString cut = clipboardPreview(QString(503, u'x'));
  QVERIFY(cut.startsWith(QString(500, u'x') + u'\n'));
  QVERIFY(cut.contains(u'3'));
  QVERIFY(clipboardPreview(QString(100, u'\n')).count(u'\n') < 20);
}

void WindowActionsTest::takesColorsFromDesktop() {
  const QPalette previous = QApplication::palette();
  const auto restore =
      qScopeGuard([&previous] { QApplication::setPalette(previous); });
  QPalette palette = previous;
  palette.setColor(QPalette::Base, QColor(0x10, 0x20, 0x30));
  QApplication::setPalette(palette);

  ghostty_config_t config = configFromText(qhostty::desktopColorConfig());
  QVERIFY(config != nullptr);
  const auto free = qScopeGuard([config] { ghostty_config_free(config); });
  QCOMPARE(ghostty_config_diagnostics_count(config), 0U);
  ghostty_config_color_s background = {};
  QVERIFY(ghostty_config_get(config, &background, "background",
                             qstrlen("background")));
  QCOMPARE(QColor(background.r, background.g, background.b),
           palette.color(QPalette::Base));
}

void WindowActionsTest::changesToDroppedFolder() {
  QCOMPARE(qhostty::changeDirectoryInput(QStringLiteral("/a b/it's")),
           QStringLiteral("\x05\x15 cd '/a b/it'\\''s'\r"));
  QVERIFY(qhostty::changeDirectoryInput(QStringLiteral("/a\rb")).isEmpty());
  QVERIFY(qhostty::changeDirectoryInput(QStringLiteral("/a\x1b")).isEmpty());

  QMimeData mime;
  QVERIFY(!qhostty::hasOnlyLocalFiles(mime));
  mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp"))});
  QVERIFY(qhostty::hasOnlyLocalFiles(mime));
  mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp")),
                QUrl(QStringLiteral("https://example.com"))});
  QVERIFY(!qhostty::hasOnlyLocalFiles(mime));
}

void WindowActionsTest::findsLocalPaths() {
  QTemporaryDir directory;
  const QString root = QFileInfo(directory.path()).canonicalFilePath();
  QVERIFY(QDir(root).mkpath(QStringLiteral("src")));
  const QStringList names{QStringLiteral("src/a.cpp"),
                          QStringLiteral("two words.txt")};
  for (const QString& name : names) {
    QFile file(root + u'/' + name);
    QVERIFY(file.open(QIODevice::WriteOnly));
  }
  const auto at = [&root](const QString& text, const QString& marker) {
    return qhostty::localPathAt(text, text.indexOf(marker), root);
  };
  const QString source = root + QStringLiteral("/src/a.cpp");
  const QString words = root + QStringLiteral("/two words.txt");

  QCOMPARE(at(QStringLiteral("x\nin src/a.cpp:12:3: error\ny"),
              QStringLiteral("a.cpp")),
           source);
  QCOMPARE(at(QStringLiteral("(see src/a.cpp)."), QStringLiteral("src")),
           source);
  QCOMPARE(at(QStringLiteral("--file=src/a.cpp"), QStringLiteral("cpp")),
           source);
  QCOMPARE(at(QUrl::fromLocalFile(source).toString(), QStringLiteral("a.cpp")),
           source);
  QCOMPARE(at(QStringLiteral("'two words.txt'  src"), QStringLiteral("words")),
           words);
  QCOMPARE(at(QStringLiteral("cat two\\ words.txt"), QStringLiteral("words")),
           words);
  QCOMPARE(qhostty::localPath(QStringLiteral("two words.txt"), root), words);

  QVERIFY(
      at(QStringLiteral("in src/b.cpp"), QStringLiteral("b.cpp")).isEmpty());
  QVERIFY(at(QStringLiteral("a src"), QStringLiteral(" ")).isEmpty());
  QVERIFY(qhostty::localPathAt(QStringLiteral("src"), -1, root).isEmpty());
  QVERIFY(qhostty::localPath(QStringLiteral("src"), {}).isEmpty());
}

void WindowActionsTest::switchesTabsByHorizontalScroll() {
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

void WindowActionsTest::enumeratesGlobalBindings() {
  QTemporaryFile file;
  QVERIFY(file.open());
  QCOMPARE(file.write("keybind = global:ctrl+shift+g=toggle_quick_terminal\n"),
           52);
  QVERIFY(file.flush());

  ghostty_config_t config = ghostty_config_new();
  QVERIFY(config != nullptr);
  const QByteArray path = file.fileName().toUtf8();
  ghostty_config_load_file(config, path.constData());
  ghostty_config_finalize(config);

  EnumeratedBinding binding;
  ghostty_config_enumerate_global_keybinds(config, &binding,
                                           &captureGlobalBinding);
  QCOMPARE(binding.count, 1);
  QCOMPARE(binding.action, QStringLiteral("toggle_quick_terminal"));
  QCOMPARE(binding.trigger.tag, GHOSTTY_TRIGGER_UNICODE);
  QCOMPARE(binding.trigger.key.unicode, static_cast<uint32_t>('g'));
  QVERIFY(binding.trigger.mods & GHOSTTY_MODS_CTRL);
  QVERIFY(binding.trigger.mods & GHOSTTY_MODS_SHIFT);
  QCOMPARE(GlobalShortcuts::sequenceForTrigger(binding.trigger),
           QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier,
                                        Qt::Key_G)));
  ghostty_config_free(config);
}

void WindowActionsTest::calculatesQuickTerminalGeometry() {
  QuickTerminalSettings settings;
  const QRect landscape(100, 50, 1920, 1080);
  QCOMPARE(settings.geometry(landscape), QRect(100, 50, 1920, 400));

  settings.position = QuickTerminalSettings::Position::Left;
  QCOMPARE(settings.geometry(landscape), QRect(100, 50, 400, 1080));

  settings.position = QuickTerminalSettings::Position::Top;
  settings.size.primary.tag = GHOSTTY_QUICK_TERMINAL_SIZE_PERCENTAGE;
  settings.size.primary.value.percentage = 50;
  settings.size.secondary.tag = GHOSTTY_QUICK_TERMINAL_SIZE_PIXELS;
  settings.size.secondary.value.pixels = 800;
  QCOMPARE(settings.geometry(landscape), QRect(660, 50, 800, 540));

  settings = {};
  settings.position = QuickTerminalSettings::Position::Center;
  QCOMPARE(settings.geometry(QRect(0, 0, 1080, 1920)),
           QRect(340, 560, 400, 800));
}

void WindowActionsTest::routesTerminalStateActions() {
  GhosttyApp ghostty;
  QVERIFY(ghostty.initialize());
  MainWindow window(&ghostty);
  TerminalWidget* terminal = window.currentTab()->activeTerminal();
  QVERIFY(terminal != nullptr);

  ghostty_action_s action{};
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

  ghostty_action_s action{};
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

  ghostty_action_s action{};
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
  QTemporaryDir home;
  QVERIFY(home.isValid());
  QDir(home.path()).mkpath(QStringLiteral("ghostty"));
  QFile config(home.filePath(QStringLiteral("ghostty/config")));
  QVERIFY(config.open(QIODevice::WriteOnly));
  config.write("split-preserve-zoom = navigation\n");
  config.close();
  const QByteArray previous = qgetenv("XDG_CONFIG_HOME");
  qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
  ghostty_sync_environ();

  {
    GhosttyApp ghostty;
    QVERIFY(ghostty.initialize());
    MainWindow window(&ghostty);
    TerminalTab* tab = window.currentTab();
    TerminalWidget* first = tab->activeTerminal();
    ghostty_action_s action{};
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

  if (previous.isEmpty()) {
    qunsetenv("XDG_CONFIG_HOME");
  } else {
    qputenv("XDG_CONFIG_HOME", previous);
  }
  ghostty_sync_environ();
}

void WindowActionsTest::colorsTabs() {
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

void WindowActionsTest::colorsTabsWithOutputAlerts() {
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

void WindowActionsTest::switchesTabsInLastUsedOrder() {
  QTemporaryDir settings;
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                     settings.path());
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

void WindowActionsTest::stylesTabBar() {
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

void WindowActionsTest::handlesTabBarClicks() {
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

void WindowActionsTest::sumsLauncherProgress() {
  LauncherProgress progress(true, nullptr);
  const int first = 0;
  const int second = 0;
  QVERIFY(!progress.total().has_value());
  progress.set(&first, 20);
  progress.set(&second, 60);
  QCOMPARE(progress.total().value(), 0.4);
  progress.set(&first, std::nullopt);
  QCOMPARE(progress.total().value(), 0.6);
  progress.set(&second, std::nullopt);
  QVERIFY(!progress.total().has_value());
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

void WindowActionsTest::showsTabOverview() {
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
  ghostty_action_s action{};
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

void WindowActionsTest::opensPresets() {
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

void WindowActionsTest::embedsTabs() {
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
    ghostty_action_s action{};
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
    QCOMPARE(closed.count(), 0);
    action.action.close_tab_mode = GHOSTTY_ACTION_CLOSE_TAB_MODE_THIS;
    QCOMPARE(tabs->handleAction(first, action), std::optional(true));
    QCOMPARE(closed.count(), 1);
  }
  QVERIFY(alive == nullptr);
}

int main(int argc, char** argv) {
  // Not the configuration of the developer.
  const QTemporaryDir configHome;
  if (!configHome.isValid()) {
    return EXIT_FAILURE;
  }
  qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());
  QCoreApplication::setOrganizationName(QStringLiteral("qhostty-test"));
  QCoreApplication::setApplicationName(QStringLiteral("qhostty-test"));
  if (ghostty_init(static_cast<uintptr_t>(argc), argv) != 0) {
    return EXIT_FAILURE;
  }
  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  QApplication application(argc, argv);
  WindowActionsTest test;
  return QTest::qExec(&test, argc, argv);
}

#include "tst_WindowActions.moc"
