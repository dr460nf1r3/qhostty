#include "MainWindow.h"

#include "BackgroundBlur.h"
#include "ClosedItems.h"
#include "CommandPalette.h"
#include "ConfigReader.h"
#include "DragMime.h"
#include "GhosttyApp.h"
#include "GlobalMenu.h"
#include "Layouts.h"
#include "Presets.h"
#include "QuickTerminalDialogs.h"
#include "RecentTabSwitcher.h"
#include "TabBar.h"
#include "TabColors.h"
#include "TabOverview.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "Toast.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDialog>
#include <QDir>
#include <QDrag>
#include <QDropEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QMenu>
#include <QMimeData>
#include <QPixmap>
#include <QScreen>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <chrono>
#include <utility>

namespace {
using namespace std::chrono_literals;

constexpr QSize defaultSize = {1000, 650};
// The focus can move to a dialog of the window first.
constexpr auto autohideDelay = 50ms;

const QString geometryKey = QStringLiteral("geometry");
const QString tabsKey = QStringLiteral("tabs");
const QString currentKey = QStringLiteral("current");
const QString optionsKey = QStringLiteral("options");
}  // namespace

MainWindow::MainWindow(GhosttyApp* app,
                       QWidget* parent,
                       const ghostty_surface_config_s* baseConfig,
                       bool createInitialTab,
                       Role role,
                       qhostty::OwnConfigPointer ownConfig)
    : QMainWindow(parent),
      m_app(app),
      m_ownConfig(std::move(ownConfig)),
      m_tabBar(new TabBar(this)),
      m_stack(new QStackedWidget(this)),
      m_recentTabs(new RecentTabSwitcher(m_stack)),
      m_role(role) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  // Terminals draw their own background, which can be translucent.
  setAttribute(Qt::WA_TranslucentBackground, true);
  setObjectName(QStringLiteral("qhostty-window"));
  setWindowTitle(QStringLiteral("Qhostty"));

  // Tabs from other windows can drop on all of the window.
  setAcceptDrops(true);

  m_tabRow = createTabRow();
  auto* central = new QWidget(this);
  m_layout = new QVBoxLayout(central);
  m_layout->setContentsMargins(0, 0, 0, 0);
  m_layout->setSpacing(0);
  m_layout->addWidget(m_tabRow);
  m_layout->addWidget(m_stack, 1);
  setCentralWidget(central);
  resize(defaultSize);
  applyConfig(config());

  connect(m_tabBar, &QTabBar::currentChanged, m_stack,
          &QStackedWidget::setCurrentIndex);
  connect(m_tabBar, &QTabBar::currentChanged, this, [this] {
    m_recentTabs->update();
    updateWindowTitle();
    if (TerminalTab* tab = currentTab()) {
      tab->setOutputAlert(false);
    }
    focusCurrentTerminal();
  });
  connect(m_tabBar, &QTabBar::tabCloseRequested, this, &MainWindow::closeTab);
  connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
    if (QWidget* page = m_stack->widget(from)) {
      m_stack->removeWidget(page);
      m_stack->insertWidget(to, page);
      m_stack->setCurrentIndex(m_tabBar->currentIndex());
    }
  });
  connect(m_tabBar, &TabBar::tabDraggedOut, this, &MainWindow::startTabDrag);
  connect(m_tabBar, &TabBar::newTabRequested, this, [this] {
    const TerminalTab* tab = currentTab();
    openInheritedTab(tab == nullptr ? nullptr : tab->activeTerminal());
  });
  connect(m_tabBar, &QTabBar::customContextMenuRequested, this,
          &MainWindow::showTabMenu);

  m_app->registerWindow(this);
  qhostty::updatePresetShortcuts(this);
  if (m_role == Role::Normal) {
    applyStartupState(config());
    qhostty::addGlobalMenu(this, m_app);
  } else {
    hideOnFocusLoss();
    new QuickTerminalDialogs(this);
  }
  if (createInitialTab) {
    addTab(baseConfig);
  }
}

MainWindow::~MainWindow() {
  qhostty::forgetBackgroundBlur(windowHandle());
  m_app->unregisterWindow(this);
}

ghostty_config_t MainWindow::config() const {
  return m_app->configFor(m_ownConfig);
}

void MainWindow::applyConfig(ghostty_config_t config) {
  // The theme of the set_window_theme action has priority.
  m_tabBar->applyConfig(config, !m_app->overridesWindowTheme());
  // The button has the colors of the bar.
  m_tabRow->setPalette(m_tabBar->palette());
  m_layout->removeWidget(m_tabRow);
  m_layout->insertWidget(m_tabBar->isAtBottom() ? 1 : 0, m_tabRow);
  for (TerminalTab* tab : tabs()) {
    tab->applyConfig(config);
  }
  m_newTabAtEnd =
      qhostty::configText(config, "window-new-tab-position") == "end";
  m_backgroundBlur =
      qhostty::configValue<int16_t>(config, "background-blur").value_or(0) != 0;
  applyBackgroundBlur();
  m_hidesMaximizedTitleBar =
      qhostty::configValue<bool>(config, "gtk-titlebar-hide-when-maximized")
          .value_or(false);
  updateTitleBar();
  updateWindowTitle();
}

void MainWindow::applyBackgroundBlur() {
  qhostty::setBackgroundBlur(windowHandle(), m_backgroundBlur);
  // On Wayland, the blur changes with the next frame of the window.
  update();
}

void MainWindow::updateTitleBar() {
  QWindow* handle = windowHandle();
  if (handle == nullptr || isQuickTerminal()) {
    return;
  }
  const bool frameless =
      windowFlags().testFlag(Qt::FramelessWindowHint) ||
      (m_hidesMaximizedTitleBar && isMaximized() && !isFullScreen());
  if (handle->flags().testFlag(Qt::FramelessWindowHint) != frameless) {
    // Not the flag of the widget, because Qt would hide the window.
    handle->setFlag(Qt::FramelessWindowHint, frameless);
  }
}

void MainWindow::showEvent(QShowEvent* event) {
  QMainWindow::showEvent(event);
  // Qt can make a new native surface each time the window is shown.
  applyBackgroundBlur();
  updateTitleBar();
}

QJsonObject MainWindow::saveState() const {
  QJsonArray savedTabs;
  for (TerminalTab* tab : tabs()) {
    savedTabs.append(tab->saveState());
  }
  QJsonObject state = {
      {geometryKey, QString::fromLatin1(saveGeometry().toBase64())},
      {tabsKey, savedTabs},
      {currentKey, m_tabBar->currentIndex()}};
  if (m_ownConfig != nullptr) {
    state.insert(optionsKey, m_ownConfig->options().toJson());
  }
  return state;
}

bool MainWindow::hasTabs(const QJsonObject& state) {
  return !state.value(tabsKey).toArray().isEmpty();
}

void MainWindow::restoreState(const QJsonObject& state) {
  restoreGeometry(
      QByteArray::fromBase64(state.value(geometryKey).toString().toLatin1()));
  if (state.contains(optionsKey)) {
    m_ownConfig = m_app->loadOwnConfig(
        qhostty::ConfigOptions::fromJson(state.value(optionsKey).toObject()));
    applyConfig(config());
  }
  const QJsonArray savedTabs = state.value(tabsKey).toArray();
  for (const QJsonValue& value : savedTabs) {
    TerminalTab* tab =
        TerminalTab::restore(m_app, m_stack, value.toObject(), m_ownConfig);
    m_tabBar->setCurrentIndex(m_tabBar->count() - 1);
    adoptTab(tab, tab->title());
  }
  m_tabBar->setCurrentIndex(state.value(currentKey).toInt());
}

int MainWindow::addTab(const ghostty_surface_config_s* baseConfig,
                       const qhostty::OwnConfigPointer& ownConfig) {
  auto* tab = new TerminalTab(m_app, m_stack, baseConfig,
                              ownConfig != nullptr ? ownConfig : m_ownConfig);
  return adoptTab(tab, tr("Terminal"));
}

int MainWindow::adoptTab(TerminalTab* tab,
                         const QString& title,
                         std::optional<int> position) {
  if (tab == nullptr) {
    return -1;
  }
  tab->setParent(m_stack);
  // A new window for an existing tab has the options of the tab.
  if (m_stack->count() == 0 && m_ownConfig == nullptr) {
    m_ownConfig = tab->activeTerminal()->ownConfig();
    if (m_ownConfig != nullptr) {
      applyConfig(config());
    }
  }
  const int next = m_newTabAtEnd || m_stack->count() == 0
                       ? m_stack->count()
                       : m_tabBar->currentIndex() + 1;
  const int index = std::clamp(position.value_or(next), 0, m_stack->count());
  m_stack->insertWidget(index, tab);
  m_tabBar->insertTab(index, title);
  m_tabBar->setCurrentIndex(index);
  connectTab(tab);
  updateTabColor(tab);
  return index;
}

int MainWindow::openTab(const QJsonObject& state) {
  TerminalTab* tab = TerminalTab::restore(m_app, m_stack, state, m_ownConfig);
  return adoptTab(tab, tab->title());
}

void MainWindow::setInputShared(bool shared) {
  m_inputShared = shared;
  for (TerminalTab* tab : tabs()) {
    tab->setInputScope(shared ? TerminalTab::InputScope::Window
                              : TerminalTab::InputScope::Terminal);
  }
}

std::optional<bool> MainWindow::handleAction(TerminalWidget* source,
                                             const ghostty_action_s& action) {
  TerminalTab* tab =
      source != nullptr ? TerminalTab::tabOf(source) : currentTab();
  const int targetIndex =
      tab != nullptr ? m_stack->indexOf(tab) : m_tabBar->currentIndex();
  if (tab != nullptr) {
    if (const std::optional<bool> result = tab->handleAction(source, action)) {
      return result;
    }
  }
  switch (action.tag) {
    case GHOSTTY_ACTION_NEW_TAB:
      openInheritedTab(source);
      return true;
    case GHOSTTY_ACTION_CLOSE_TAB:
      closeTabs(action.action.close_tab_mode, tab);
      return true;
    case GHOSTTY_ACTION_MOVE_TAB: {
      const int count = m_tabBar->count();
      if (targetIndex < 0 || count < 2) {
        return false;
      }
      m_tabBar->moveTab(
          targetIndex,
          TerminalTab::movedIndex(
              targetIndex, static_cast<int>(action.action.move_tab.amount),
              count));
      return true;
    }
    case GHOSTTY_ACTION_GOTO_TAB:
      if (const auto target = action.action.goto_tab;
          (target == GHOSTTY_GOTO_TAB_NEXT ||
           target == GHOSTTY_GOTO_TAB_PREVIOUS) &&
          source != nullptr && source->handlesCtrlTab() &&
          GhosttyApp::lastUsedTabOrder()) {
        QWidget* page =
            m_recentTabs->next(target == GHOSTTY_GOTO_TAB_NEXT
                                   ? RecentTabSwitcher::Direction::Forward
                                   : RecentTabSwitcher::Direction::Backward);
        if (page == nullptr) {
          return false;
        }
        m_tabBar->setCurrentIndex(m_stack->indexOf(page));
        return true;
      }
      return selectTab(static_cast<int>(action.action.goto_tab));
    case GHOSTTY_ACTION_TOGGLE_MAXIMIZE:
      setWindowState(windowState() ^ Qt::WindowMaximized);
      return true;
    case GHOSTTY_ACTION_TOGGLE_FULLSCREEN:
      // Keeps the maximized state.
      setWindowState(windowState() ^ Qt::WindowFullScreen);
      return true;
    case GHOSTTY_ACTION_TOGGLE_COMMAND_PALETTE:
      toggleCommandPalette(source);
      return true;
    case GHOSTTY_ACTION_TOGGLE_WINDOW_DECORATIONS:
      changeWindowFlag(Qt::FramelessWindowHint,
                       !windowFlags().testFlag(Qt::FramelessWindowHint));
      return true;
    case GHOSTTY_ACTION_FLOAT_WINDOW: {
      const auto mode = action.action.float_window;
      changeWindowFlag(Qt::WindowStaysOnTopHint,
                       mode == GHOSTTY_FLOAT_WINDOW_TOGGLE
                           ? !windowFlags().testFlag(Qt::WindowStaysOnTopHint)
                           : mode == GHOSTTY_FLOAT_WINDOW_ON);
      return true;
    }
    case GHOSTTY_ACTION_TOGGLE_TAB_OVERVIEW:
      toggleTabOverview();
      return true;
    case GHOSTTY_ACTION_PRESENT_TERMINAL:
      if (tab == nullptr || !tab->present(source)) {
        return false;
      }
      m_tabBar->setCurrentIndex(targetIndex);
      show();
      raise();
      activateWindow();
      return true;
    case GHOSTTY_ACTION_RESET_WINDOW_SIZE:
      resize(m_initialSize.value_or(defaultSize));
      return true;
    case GHOSTTY_ACTION_PROMPT_TITLE:
      if (tab == nullptr) {
        return false;
      }
      promptTitle(action.action.prompt_title, tab, source);
      return true;
    case GHOSTTY_ACTION_SET_WINDOW_TITLE:
      setTitleOverride(QString::fromUtf8(action.action.set_title.title));
      return true;
    case GHOSTTY_ACTION_MOVE_TAB_TO_NEW_WINDOW:
      if (targetIndex < 0 || isQuickTerminal()) {
        return false;
      }
      detachTab(targetIndex);
      return true;
    case GHOSTTY_ACTION_RESIZE_WINDOW:
      return resizeTerminal(tab, source, action.action.resize_window);
    case GHOSTTY_ACTION_CLOSE_WINDOW:
      close();
      return true;
    default:
      return std::nullopt;
  }
}

TerminalTab* MainWindow::currentTab() const {
  return qobject_cast<TerminalTab*>(m_stack->currentWidget());
}

QList<TerminalTab*> MainWindow::tabs() const {
  QList<TerminalTab*> result;
  for (int index = 0; index < m_stack->count(); ++index) {
    if (auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index))) {
      result.append(tab);
    }
  }
  return result;
}

void MainWindow::openInheritedTab(TerminalWidget* source) {
  if (source == nullptr) {
    addTab();
    return;
  }
  ghostty_surface_config_s config =
      source->inheritedConfig(GHOSTTY_SURFACE_CONTEXT_TAB);
  addTab(&config, source->ownConfig());
  source->freeInheritedConfig(config);
}

void MainWindow::changeWindowFlag(Qt::WindowType flag, bool enabled) {
  // Qt hides the window, and can forget its geometry.
  const bool wasVisible = isVisible();
  const QRect previousGeometry = geometry();
  const Qt::WindowStates previousState = windowState();
  setWindowFlag(flag, enabled);
  setGeometry(previousGeometry);
  setWindowState(previousState);
  if (wasVisible) {
    show();
  }
}

void MainWindow::promptTitle(ghostty_action_prompt_title_e kind,
                             TerminalTab* tab,
                             TerminalWidget* source) {
  auto* dialog = new QInputDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(tr("Change title"));
  dialog->setLabelText(tr("Title:"));
  // The tab and the terminal are the contexts of the connections, because
  // they can close before the dialog.
  if (kind == GHOSTTY_PROMPT_TITLE_TAB) {
    dialog->setTextValue(tab->title());
    connect(dialog, &QInputDialog::textValueSelected, tab,
            &TerminalTab::setTitleOverride);
  } else if (kind == GHOSTTY_PROMPT_TITLE_WINDOW) {
    dialog->setTextValue(windowTitle());
    connect(dialog, &QInputDialog::textValueSelected, this,
            &MainWindow::setTitleOverride);
  } else if (source != nullptr) {
    dialog->setTextValue(source->title());
    connect(dialog, &QInputDialog::textValueSelected, source,
            &TerminalWidget::setTitle);
  }
  dialog->open();
}

void MainWindow::setTitleOverride(const QString& title) {
  m_titleOverride = title;
  updateWindowTitle();
}

void MainWindow::applyInitialSize(const QSize& size) {
  if (!m_initialSize) {
    m_initialSize = size;
    resize(size);
  }
}

void MainWindow::focusCurrentTerminal() {
  const TerminalTab* tab = currentTab();
  if (tab != nullptr && tab->activeTerminal() != nullptr) {
    tab->activeTerminal()->setFocus(Qt::OtherFocusReason);
  }
}

bool MainWindow::hasRunningProcess() const {
  const QList<TerminalTab*> all = tabs();
  return std::any_of(all.cbegin(), all.cend(), [](const TerminalTab* tab) {
    return tab->hasRunningProcess();
  });
}

QStringList MainWindow::runningPrograms() const {
  QStringList programs;
  for (const TerminalTab* tab : tabs()) {
    programs += tab->runningPrograms();
  }
  return programs;
}

bool MainWindow::canClose() {
  return !hasRunningProcess() ||
         m_app->confirmClose(
             this, tr("Close window?"),
             tr("One or more processes are still running in this window."),
             runningPrograms());
}

void MainWindow::closeConfirmed() {
  m_closeState = CloseState::Confirmed;
  close();
}

void MainWindow::changeEvent(QEvent* event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange) {
    updateTitleBar();
  }
  // A new color scheme changes the tab colors.
  if (event->type() == QEvent::PaletteChange) {
    for (TerminalTab* tab : tabs()) {
      updateTabColor(tab);
    }
  }
}

bool MainWindow::ownsFocus() const {
  if (QApplication::activePopupWidget() != nullptr) {
    return true;
  }
  // The window of a file dialog can be in another process.
  const QList<QDialog*> dialogs = findChildren<QDialog*>();
  if (std::any_of(dialogs.cbegin(), dialogs.cend(), [](const QDialog* dialog) {
        return dialog->isModal() && dialog->isVisible();
      })) {
    return true;
  }
  const QWindow* focused = QGuiApplication::focusWindow();
  // With Qt 6.12, a dialog can be without a transient parent.
  return focused != nullptr &&
         QuickTerminalDialogs::owns(this, QWidget::find(focused->winId()));
}

void MainWindow::hideOnFocusLoss() {
  connect(qGuiApp, &QGuiApplication::focusWindowChanged, this,
          [this, hadFocus = false]() mutable {
            const bool hasFocus = ownsFocus();
            if (!std::exchange(hadFocus, hasFocus) || hasFocus) {
              return;
            }
            // For a moment, no window has the focus when it moves to a dialog.
            QTimer::singleShot(autohideDelay, this, [this] {
              if (m_quickTerminalAutohide && isVisible() && !ownsFocus()) {
                hide();
              }
            });
          });
}

void MainWindow::closeEvent(QCloseEvent* event) {
  if (isQuickTerminal() && m_closeState == CloseState::Default) {
    event->ignore();
    hide();
    return;
  }
  if (m_closeState != CloseState::Confirmed && !canClose()) {
    event->ignore();
    return;
  }
  if (!isQuickTerminal()) {
    m_app->saveSession(this);
    if (m_app->endsWithout(this)) {
      // The closed terminals would keep the application running.
      m_app->closedItems()->clear();
    } else {
      keepTabs();
    }
  }
  event->accept();
}

void MainWindow::closeTab(int index) {
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  const QPointer<MainWindow> self = this;
  if (tab != nullptr && tab->canClose() && self != nullptr) {
    removeTab(tab);
  }
}

void MainWindow::closeTabs(ghostty_action_close_tab_mode_e mode,
                           TerminalTab* source) {
  const int sourceIndex = m_stack->indexOf(source);
  // Tabs can close during the question.
  QList<QPointer<TerminalTab>> closing;
  for (TerminalTab* tab : tabs()) {
    const bool other = tab != source;
    if (mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER ? other
        : mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT
            ? m_stack->indexOf(tab) > sourceIndex
            : !other) {
      closing.prepend(tab);
    }
  }
  if (closing.size() == 1) {
    // Has the question for one tab.
    closeTab(m_stack->indexOf(closing.constFirst()));
    return;
  }
  const bool running = std::any_of(
      closing.cbegin(), closing.cend(),
      [](const TerminalTab* tab) { return tab->hasRunningProcess(); });
  QStringList programs;
  for (const QPointer<TerminalTab>& tab : std::as_const(closing)) {
    programs += tab->runningPrograms();
  }
  if (running &&
      !m_app->confirmClose(
          this, tr("Close tabs?"),
          tr("One or more processes are still running in these tabs."),
          programs)) {
    return;
  }
  for (const QPointer<TerminalTab>& tab : std::as_const(closing)) {
    if (tab != nullptr) {
      removeTab(tab);
    }
  }
}

void MainWindow::removeTab(TerminalTab* tab) {
  const int index = m_stack->indexOf(tab);
  if (index < 0) {
    return;
  }
  // The window closes with its last tab.
  if (m_stack->count() > 1 || !keepTabs()) {
    const TakenTab taken = takeTab(index);
    if (!m_app->closedItems()->keep(
            ClosedTab{taken.tab, taken.title, index, this})) {
      // A signal of the tab can be the caller. The window must not go first.
      taken.tab->setParent(this);
      taken.tab->deleteLater();
    }
  }
  closeIfEmpty();
}

bool MainWindow::keepTabs() {
  if (isQuickTerminal() || m_stack->count() == 0) {
    return false;
  }
  ClosedWindow closed;
  closed.currentIndex = m_tabBar->currentIndex();
  closed.geometry = saveGeometry();
  for (TerminalTab* tab : tabs()) {
    const int index = m_stack->indexOf(tab);
    closed.tabs.append({tab, m_tabBar->tabText(index), index, nullptr});
  }
  if (!m_app->closedItems()->keep(closed)) {
    return false;
  }
  while (m_stack->count() > 0) {
    takeTab(0);
  }
  return true;
}

MainWindow::TakenTab MainWindow::takeTab(int index) {
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr) {
    return {};
  }
  TakenTab taken = {tab, m_tabBar->tabText(index)};
  m_stack->removeWidget(tab);
  m_tabBar->removeTab(index);
  disconnect(tab, nullptr, this, nullptr);
  tab->setParent(nullptr);
  return taken;
}

void MainWindow::closeIfEmpty() {
  if (m_tabBar->count() == 0) {
    m_closeState = CloseState::Empty;
    close();
  }
}

void MainWindow::detachTab(int index, std::optional<QPoint> position) {
  const auto [tab, title] = takeTab(index);
  if (tab == nullptr) {
    return;
  }

  MainWindow* detached = openInNewWindow(tab, title);
  if (position.has_value()) {
    detached->move(*position);
  }
  closeIfEmpty();
}

MainWindow* MainWindow::openInNewWindow(TerminalTab* tab,
                                        const QString& title) {
  auto* window = new MainWindow(m_app, nullptr, nullptr, false);
  window->adoptTab(tab, title);
  window->resize(size());
  window->show();
  return window;
}

MainWindow* MainWindow::ownerOf(const TerminalTab* tab) {
  for (QWidget* widget : QApplication::topLevelWidgets()) {
    auto* window = qobject_cast<MainWindow*>(widget);
    if (window != nullptr &&
        window->m_stack->indexOf(const_cast<TerminalTab*>(tab)) >= 0) {
      return window;
    }
  }
  return nullptr;
}

QWidget* MainWindow::createTabRow() {
  auto* row = new QWidget(this);
  row->setAutoFillBackground(true);
  auto* layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(m_tabBar, 1);

  auto* button = new QToolButton(row);
  button->setObjectName(QStringLiteral("qhostty-new-tab"));
  button->setIcon(QIcon::fromTheme(
      QStringLiteral("tab-new"), QIcon::fromTheme(QStringLiteral("list-add"))));
  button->setText(QStringLiteral("+"));
  button->setToolTip(tr("New Tab"));
  button->setAccessibleName(tr("New Tab"));
  button->setAutoRaise(true);
  // The keyboard stays with the terminal.
  button->setFocusPolicy(Qt::NoFocus);
  connect(button, &QToolButton::clicked, m_tabBar, &TabBar::newTabRequested);
  auto* menu = new QMenu(button);
  menu->setObjectName(QStringLiteral("qhostty-new-tab-menu"));
  qhostty::addPresetMenu(menu, this);
  qhostty::addPlacesMenu(menu, this);
  qhostty::addSshMenu(menu, this);
  qhostty::addLayoutMenu(menu, this);
  button->setMenu(menu);
  button->setPopupMode(QToolButton::MenuButtonPopup);
  layout->addWidget(button);

  connect(m_tabBar, &TabBar::visibilityChanged, row, &QWidget::setVisible);
  return row;
}

void MainWindow::showTabMenu(const QPoint& position) {
  const int index = m_tabBar->tabAt(position);
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr) {
    return;
  }
  auto* menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  // The tab can close or move while the menu is open.
  const auto add = [menu, tab](const QString& icon, const QString& text,
                               const auto& slot) {
    QAction* action = menu->addAction(QIcon::fromTheme(icon), text);
    connect(action, &QAction::triggered, tab, slot);
    return action;
  };
  add(QStringLiteral("edit-rename"), tr("Rename Tab…"),
      [this, tab] { promptTitle(GHOSTTY_PROMPT_TITLE_TAB, tab, nullptr); });
  addTabColorMenu(menu, tab);
  add(QStringLiteral("tab-detach"), tr("Detach Tab"),
      [this, tab] { detachTab(m_stack->indexOf(tab)); });
  menu->addSeparator();
  add(QStringLiteral("tab-close"), tr("Close Tab"),
      [this, tab] { closeTab(m_stack->indexOf(tab)); });
  add(QStringLiteral("tab-close-other"), tr("Close Other Tabs"), [this, tab] {
    closeTabs(GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER, tab);
  })->setEnabled(m_tabBar->count() > 1);
  menu->popup(m_tabBar->mapToGlobal(position));
}

void MainWindow::startTabDrag(int index) {
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr) {
    return;
  }

  auto* mime = new QMimeData();
  qhostty::setDragPointer(*mime, qhostty::tabMimeType, tab);
  // This window can close during the drag, so it cannot own the drag.
  auto* drag = new QDrag(m_app);
  drag->setMimeData(mime);
  drag->setPixmap(m_tabBar->grab(m_tabBar->tabRect(index)));

  const QPointer<TerminalTab> dragged = tab;
  const QPointer<MainWindow> self = this;
  const Qt::DropAction action = drag->exec(Qt::MoveAction);
  if (self == nullptr) {
    return;
  }
  if (action == Qt::IgnoreAction && dragged != nullptr &&
      ownerOf(dragged) == this && m_tabBar->count() > 1) {
    // Dropped outside of every window: open the tab in a new window.
    detachTab(m_stack->indexOf(dragged), QCursor::pos());
    return;
  }
  // The drop target took the tab. Close this window here, not during the
  // drop, because the drag still uses it.
  closeIfEmpty();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  dragMoveEvent(event);
}

void MainWindow::dragMoveEvent(QDragMoveEvent* event) {
  auto* tab = qhostty::dragPointer<TerminalTab>(*event->mimeData(),
                                                qhostty::tabMimeType);
  MainWindow* source = tab == nullptr ? nullptr : ownerOf(tab);
  // A drop on the own window keeps the tab where it is.
  if (source != nullptr && (source == this || !isQuickTerminal())) {
    event->acceptProposedAction();
  } else {
    event->ignore();
  }
}

void MainWindow::dropEvent(QDropEvent* event) {
  auto* tab = qhostty::dragPointer<TerminalTab>(*event->mimeData(),
                                                qhostty::tabMimeType);
  MainWindow* source = tab == nullptr ? nullptr : ownerOf(tab);
  if (source == nullptr || (source != this && isQuickTerminal())) {
    return;
  }
  event->acceptProposedAction();
  if (source == this) {
    return;
  }

  const TakenTab taken = source->takeTab(source->m_stack->indexOf(tab));
  const int index = m_tabBar->isVisible()
                        ? m_tabBar->tabAt(m_tabBar->mapFrom(
                              this, event->position().toPoint()))
                        : -1;
  adoptTab(taken.tab, taken.title);
  if (index >= 0) {
    m_tabBar->moveTab(m_tabBar->currentIndex(), index);
  }
  activateWindow();
}

void MainWindow::connectTab(TerminalTab* tab) {
  disconnect(tab, nullptr, this, nullptr);
  if (m_inputShared) {
    tab->setInputScope(TerminalTab::InputScope::Window);
  } else if (tab->inputScope() == TerminalTab::InputScope::Window) {
    // The tab comes from another window.
    tab->setInputScope(TerminalTab::InputScope::Terminal);
  }
  connect(tab, &TerminalTab::titleChanged, this,
          [this, tab](const QString& title) { updateTabTitle(tab, title); });
  connect(tab, &TerminalTab::colorRoleChanged, this,
          [this, tab] { updateTabColor(tab); });
  connect(tab, &TerminalTab::outputAlertChanged, this,
          [this, tab] { updateTabColor(tab); });
  connect(tab, &TerminalTab::closeRequested, this, &MainWindow::removeTab);
  connect(tab, &TerminalTab::configChanged, this,
          [this, tab](ghostty_config_t config) {
            // A tab can have options that are not for the window.
            if (tab->activeTerminal()->ownConfig() == m_ownConfig) {
              applyConfig(config);
            }
          });
  connect(tab, &TerminalTab::newTabRequested, this,
          [this](TerminalWidget* terminal) {
            if (TerminalTab* moved =
                    TerminalTab::moveToNewTab(m_app, terminal, m_stack)) {
              adoptTab(moved, moved->title());
            }
          });
  connect(tab, &TerminalTab::newWindowRequested, this,
          [this](TerminalWidget* terminal) {
            if (TerminalTab* moved =
                    TerminalTab::moveToNewTab(m_app, terminal, nullptr)) {
              openInNewWindow(moved, moved->title());
            }
          });
  // The last split moved to another tab.
  connect(tab, &TerminalTab::emptied, this, &MainWindow::removeTab);
}

void MainWindow::addTabColorMenu(QMenu* menu, TerminalTab* tab) {
  QMenu* colors = menu->addMenu(QIcon::fromTheme(QStringLiteral("fill-color")),
                                tr("Color"));
  const auto addRole = [colors, tab](qhostty::TabColorRole role,
                                     const QString& label) {
    QAction* action = colors->addAction(qhostty::tabColorIcon(role), label);
    action->setCheckable(true);
    action->setChecked(tab->userColorRole() == role);
    connect(action, &QAction::triggered, tab,
            [tab, role] { tab->setColorRole(role); });
  };
  addRole(qhostty::TabColorRole::None, tr("None"));
  colors->addSeparator();
  for (const qhostty::TabColorRole role : qhostty::tabColorRoles()) {
    addRole(role, qhostty::tabColorLabel(role));
  }
}

void MainWindow::updateTabColor(TerminalTab* tab) {
  const int index = m_stack->indexOf(tab);
  if (index >= 0) {
    m_tabBar->setTabColor(index, tab->colorRole(), tab->outputAlert());
  }
}

void MainWindow::updateTabTitle(TerminalTab* tab, const QString& title) {
  const int index = m_stack->indexOf(tab);
  if (index < 0 || title.isEmpty()) {
    return;
  }
  m_tabBar->setTabText(index, title);
  m_tabBar->setTabToolTip(index, title);
  if (index == m_tabBar->currentIndex()) {
    updateWindowTitle();
  }
}

void MainWindow::applyStartupState(ghostty_config_t config) {
  if (qhostty::configText(config, "window-decoration") == "none") {
    setWindowFlag(Qt::FramelessWindowHint, true);
  }
  const QByteArrayView fullscreen = qhostty::configText(config, "fullscreen");
  if (!fullscreen.isNull() && fullscreen != "false") {
    setWindowState(windowState() | Qt::WindowFullScreen);
  } else if (qhostty::configValue<bool>(config, "maximize").value_or(false)) {
    setWindowState(windowState() | Qt::WindowMaximized);
  }

  // The terminal sets the configured title later. Set it now so that the
  // window has it when it appears.
  const QByteArrayView title = qhostty::configText(config, "title");
  if (!title.isEmpty()) {
    setWindowTitle(QString::fromUtf8(title));
  }
}

void MainWindow::showToast(const QString& message) {
  if (m_toast == nullptr) {
    m_toast = new Toast(centralWidget());
  }
  m_toast->showMessage(message);
}

void MainWindow::updateWindowTitle() {
  TerminalTab* tab = currentTab();
  QString title = m_titleOverride;
  if (title.isEmpty() && tab != nullptr) {
    title = tab->title();
  }

  // GTK Ghostty shows window-subtitle below the title. Qt windows have no
  // subtitle, so it follows the title.
  const TerminalWidget* terminal =
      tab == nullptr ? nullptr : tab->activeTerminal();
  if (qhostty::configText(config(), "window-subtitle") == "working-directory" &&
      terminal != nullptr && !terminal->workingDirectory().isEmpty()) {
    QString directory = terminal->workingDirectory();
    const QString home = QDir::homePath();
    if (directory == home || directory.startsWith(home + u'/')) {
      directory.replace(0, home.size(), QStringLiteral("~"));
    }
    title = title.isEmpty() ? directory
                            : title + QStringLiteral(" \u2014 ") + directory;
  }
  if (!title.isEmpty()) {
    setWindowTitle(title);
  }
}

bool MainWindow::resizeTerminal(TerminalTab* tab,
                                TerminalWidget* terminal,
                                const ghostty_action_resize_window_s& size) {
  // As in GTK: a program can resize the window only if it is alone in it. Qt
  // does not tell if a window is tiled.
  if (tab == nullptr || terminal == nullptr || tab->terminals().size() != 1 ||
      m_tabBar->count() != 1 || isQuickTerminal() || isFullScreen() ||
      isMaximized()) {
    return false;
  }

  // The tab bar and the scrollbar keep their size.
  const QSize extra = this->size() - terminal->contentsRect().size();
  const QSize available =
      screen()->availableSize() - (frameSize() - this->size());
  const auto target = [](uint32_t requested, int current, int extraSize,
                         int limit) {
    return requested == 0 ? current
                          : static_cast<int>((std::min)(
                                qint64{requested} + extraSize, qint64{limit}));
  };
  resize(target(size.width, width(), extra.width(), available.width()),
         target(size.height, height(), extra.height(), available.height()));
  return true;
}

void MainWindow::toggleTabOverview() {
  if (m_tabOverview != nullptr) {
    m_tabOverview->close();
    return;
  }

  QList<TabOverview::Tab> previews;
  for (int index = 0; index < m_stack->count(); ++index) {
    previews.append({m_tabBar->tabText(index), m_stack->widget(index)->grab()});
  }
  m_tabOverview =
      new TabOverview(previews, m_tabBar->currentIndex(), centralWidget());

  // A tab can close or move while the overview is open.
  QList<QPointer<QWidget>> pages;
  for (int index = 0; index < m_stack->count(); ++index) {
    pages.append(m_stack->widget(index));
  }
  connect(m_tabOverview, &TabOverview::tabSelected, this,
          [this, pages](int index) {
            if (const int current = m_stack->indexOf(pages.at(index));
                current >= 0) {
              m_tabBar->setCurrentIndex(current);
            }
          });
  connect(m_tabOverview, &TabOverview::closed, this,
          &MainWindow::focusCurrentTerminal);
  m_tabOverview->show();
  m_tabOverview->raise();
  m_tabOverview->setFocus(Qt::OtherFocusReason);
}

void MainWindow::toggleCommandPalette(TerminalWidget* source) {
  if (m_commandPalette != nullptr) {
    m_commandPalette->close();
    return;
  }
  if (source == nullptr && currentTab() != nullptr) {
    source = currentTab()->activeTerminal();
  }
  if (source == nullptr) {
    return;
  }

  m_commandPalette = new CommandPalette(
      source->config(), source,
      findChildren<TerminalWidget*>(Qt::FindChildrenRecursively),
      centralWidget());
  m_commandPalette->raise();
  m_commandPalette->show();
}

bool MainWindow::selectTab(int value) {
  const int index = TerminalTab::targetIndex(value, m_tabBar->currentIndex(),
                                             m_tabBar->count());
  if (index < 0 || index == m_tabBar->currentIndex()) {
    return false;
  }
  m_tabBar->setCurrentIndex(index);
  return true;
}
