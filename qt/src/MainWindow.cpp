#include "MainWindow.h"

#include "BackgroundBlur.h"
#include "CommandPalette.h"
#include "DragMime.h"
#include "GhosttyApp.h"
#include "GlobalMenu.h"
#include "TabColors.h"
#include "TabOverview.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDebug>
#include <QDir>
#include <QDrag>
#include <QDropEvent>
#include <QEvent>
#include <QFont>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

MainWindow::MainWindow(GhosttyApp* app,
                       QWidget* parent,
                       const ghostty_surface_config_s* baseConfig,
                       bool createInitialTab,
                       Role role)
    : QMainWindow(parent),
      m_app(app),
      m_tabBar(new QTabBar(this)),
      m_stack(new QStackedWidget(this)),
      m_role(role) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  // Terminals draw their own background, which can be translucent.
  setAttribute(Qt::WA_TranslucentBackground, true);
  setObjectName(QStringLiteral("qhostty-window"));
  setWindowTitle(QStringLiteral("Qhostty"));

  m_tabBar->setObjectName(QStringLiteral("qhostty-tabs"));
  m_tabBar->setDocumentMode(true);
  m_tabBar->setMovable(true);
  m_tabBar->setTabsClosable(true);
  m_tabBar->setElideMode(Qt::ElideRight);
  m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
  // Tabs can be dragged to other windows, or out to a new window.
  m_tabBar->installEventFilter(this);
  // Tabs from other windows can drop on all of the window.
  setAcceptDrops(true);
  m_tabBar->setAutoFillBackground(true);

  auto* central = new QWidget(this);
  m_layout = new QVBoxLayout(central);
  m_layout->setContentsMargins(0, 0, 0, 0);
  m_layout->setSpacing(0);
  m_layout->addWidget(m_tabBar);
  m_layout->addWidget(m_stack, 1);
  setCentralWidget(central);
  resize(1000, 650);
  applyConfig(m_app->config());

  connect(m_tabBar, &QTabBar::currentChanged, m_stack,
          &QStackedWidget::setCurrentIndex);
  connect(m_tabBar, &QTabBar::currentChanged, this, [this](int) {
    updateRecentTabs();
    updateWindowTitle();
    if (TerminalTab* tab = currentTab(); tab != nullptr) {
      tab->setOutputAlert(false);
      if (tab->activeTerminal() != nullptr) {
        tab->activeTerminal()->setFocus(Qt::OtherFocusReason);
      }
    }
  });
  connect(m_tabBar, &QTabBar::tabCloseRequested, this, &MainWindow::closeTab);
  connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
    QWidget* page = m_stack->widget(from);
    if (page == nullptr) {
      return;
    }
    m_stack->removeWidget(page);
    m_stack->insertWidget(to, page);
    m_stack->setCurrentIndex(to);
  });
  connect(m_tabBar, &QTabBar::customContextMenuRequested, this,
          [this](const QPoint& position) {
            const int index = m_tabBar->tabAt(position);
            if (index < 0) {
              return;
            }
            QMenu menu(this);
            QAction* detach = menu.addAction(tr("Detach Tab"));
            addTabColorMenu(&menu, qobject_cast<TerminalTab*>(
                                       m_stack->widget(index)));
            if (menu.exec(m_tabBar->mapToGlobal(position)) == detach) {
              detachTab(index);
            }
          });

  m_app->registerWindow(this);
  if (m_role == Role::Normal) {
    applyStartupState(m_app->config());
    qhostty::addGlobalMenu(this, m_app);
  }
  if (createInitialTab) {
    addTab(baseConfig);
  }
}

MainWindow::~MainWindow() {
  qhostty::forgetBackgroundBlur(windowHandle());
  m_app->unregisterWindow(this);
}

void MainWindow::applyConfig(ghostty_config_t config) {
  const char* value = nullptr;
  if (config != nullptr &&
      ghostty_config_get(config, static_cast<void*>(&value),
                         "window-show-tab-bar",
                         std::strlen("window-show-tab-bar")) &&
      value != nullptr) {
    if (std::strcmp(value, "always") == 0) {
      m_tabBarVisibility = TabBarVisibility::Always;
    } else if (std::strcmp(value, "never") == 0) {
      m_tabBarVisibility = TabBarVisibility::Never;
    } else {
      m_tabBarVisibility = TabBarVisibility::Auto;
    }
  } else {
    m_tabBarVisibility = TabBarVisibility::Auto;
  }
  updateTabBarVisibility();

  bool wideTabs = true;
  const char* tabsLocation = nullptr;
  if (config != nullptr) {
    ghostty_config_get(config, &wideTabs, "gtk-wide-tabs",
                       std::strlen("gtk-wide-tabs"));
    ghostty_config_get(config, static_cast<void*>(&tabsLocation),
                       "gtk-tabs-location", std::strlen("gtk-tabs-location"));
  }
  m_tabBar->setExpanding(wideTabs);
  const bool bottom =
      tabsLocation != nullptr && std::strcmp(tabsLocation, "bottom") == 0;
  m_tabBar->setShape(bottom ? QTabBar::RoundedSouth : QTabBar::RoundedNorth);
  if (m_layout != nullptr) {
    m_layout->removeWidget(m_tabBar);
    m_layout->insertWidget(bottom ? 1 : 0, m_tabBar);
  }

  for (int index = 0; index < m_stack->count(); ++index) {
    if (auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index))) {
      tab->applyConfig(config);
    }
  }

  const char* tabPosition = nullptr;
  m_newTabAtEnd = config != nullptr &&
                  ghostty_config_get(config, static_cast<void*>(&tabPosition),
                                     "window-new-tab-position",
                                     std::strlen("window-new-tab-position")) &&
                  tabPosition != nullptr &&
                  std::strcmp(tabPosition, "end") == 0;

  const char* closeTabFocus = nullptr;
  m_closeTabFocusLeft =
      config != nullptr &&
      ghostty_config_get(config, static_cast<void*>(&closeTabFocus),
                         "window-close-tab-focus",
                         std::strlen("window-close-tab-focus")) &&
      closeTabFocus != nullptr && std::strcmp(closeTabFocus, "left") == 0;
  applyCloseTabFocus();

  applyTabBarStyle(config);

  int16_t blur = 0;
  m_backgroundBlur = config != nullptr &&
                     ghostty_config_get(config, &blur, "background-blur",
                                        std::strlen("background-blur")) &&
                     blur != 0;
  applyBackgroundBlur();
  updateWindowTitle();
}

void MainWindow::applyTabBarStyle(ghostty_config_t config) {
  const char* family = nullptr;
  QFont font;
  if (config != nullptr &&
      ghostty_config_get(config, static_cast<void*>(&family),
                         "window-title-font-family",
                         std::strlen("window-title-font-family")) &&
      family != nullptr && family[0] != '\0') {
    font.setFamily(QString::fromUtf8(family));
  }
  m_tabBar->setFont(font);

  // window-theme = ghostty: the colors of the terminal. The theme of the
  // set_window_theme action has priority.
  const char* theme = nullptr;
  QPalette palette;
  if (config != nullptr && !m_app->overridesWindowTheme() &&
      ghostty_config_get(config, static_cast<void*>(&theme), "window-theme",
                         std::strlen("window-theme")) &&
      theme != nullptr && std::strcmp(theme, "ghostty") == 0) {
    const auto color = [config](const char* titlebar, const char* terminal) {
      ghostty_config_color_s value{};
      if (!ghostty_config_get(config, &value, titlebar,
                              std::strlen(titlebar))) {
        ghostty_config_get(config, &value, terminal, std::strlen(terminal));
      }
      return QColor(value.r, value.g, value.b);
    };
    const QColor background = color("window-titlebar-background", "background");
    const QColor foreground = color("window-titlebar-foreground", "foreground");
    palette = QPalette(foreground, background, background.lighter(150),
                       background.darker(150), background.darker(120),
                       foreground, background);
  }
  m_tabBar->setPalette(palette);
}

void MainWindow::applyBackgroundBlur() {
  qhostty::setBackgroundBlur(windowHandle(), m_backgroundBlur);
  // On Wayland, the blur changes with the next frame of the window.
  update();
}

void MainWindow::showEvent(QShowEvent* event) {
  QMainWindow::showEvent(event);
  // Qt can make a new native surface each time the window is shown.
  applyBackgroundBlur();
}

namespace {
const QString geometryKey = QStringLiteral("geometry");
const QString tabsKey = QStringLiteral("tabs");
const QString currentKey = QStringLiteral("current");
}  // namespace

QJsonObject MainWindow::saveState() const {
  QJsonArray tabs;
  for (int index = 0; index < m_stack->count(); ++index) {
    if (auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index))) {
      tabs.append(tab->saveState());
    }
  }
  return {{geometryKey, QString::fromLatin1(saveGeometry().toBase64())},
          {tabsKey, tabs},
          {currentKey, m_tabBar->currentIndex()}};
}

bool MainWindow::hasTabs(const QJsonObject& state) {
  return !state.value(tabsKey).toArray().isEmpty();
}

void MainWindow::restoreState(const QJsonObject& state) {
  restoreGeometry(QByteArray::fromBase64(
      state.value(geometryKey).toString().toLatin1()));
  const QJsonArray tabs = state.value(tabsKey).toArray();
  for (const QJsonValue& value : tabs) {
    TerminalTab* tab = TerminalTab::restore(m_app, m_stack, value.toObject());
    m_tabBar->setCurrentIndex(m_tabBar->count() - 1);
    adoptTab(tab, tab->title());
  }
  m_tabBar->setCurrentIndex(state.value(currentKey).toInt());
}

int MainWindow::addTab(const ghostty_surface_config_s* baseConfig) {
  auto* tab = new TerminalTab(m_app, m_stack, baseConfig);
  return adoptTab(tab, tr("Terminal"));
}

int MainWindow::adoptTab(TerminalTab* tab, const QString& title) {
  if (tab == nullptr) {
    return -1;
  }
  tab->setParent(m_stack);
  const int index = m_newTabAtEnd || m_stack->count() == 0
                        ? m_stack->count()
                        : m_tabBar->currentIndex() + 1;
  m_stack->insertWidget(index, tab);
  m_tabBar->insertTab(index, title);
  m_tabBar->setCurrentIndex(index);
  updateTabBarVisibility();
  connectTab(tab);
  updateTabColor(tab);
  return index;
}

std::optional<bool> MainWindow::handleAction(TerminalWidget* source,
                                             const ghostty_action_s& action) {
  TerminalTab* tab = source != nullptr ? tabFor(source) : currentTab();
  const int targetIndex =
      tab != nullptr ? m_stack->indexOf(tab) : m_tabBar->currentIndex();
  switch (action.tag) {
    case GHOSTTY_ACTION_NEW_TAB: {
      ghostty_surface_config_s config =
          source != nullptr
              ? source->inheritedConfig(GHOSTTY_SURFACE_CONTEXT_TAB)
              : ghostty_surface_config_new();
      addTab(&config);
      if (source != nullptr) {
        source->freeInheritedConfig(config);
      }
      return true;
    }
    case GHOSTTY_ACTION_CLOSE_TAB: {
      if (action.action.close_tab_mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER) {
        for (int index = m_tabBar->count() - 1; index >= 0; --index) {
          if (index != targetIndex) {
            closeTab(index);
          }
        }
      } else if (action.action.close_tab_mode ==
                 GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT) {
        for (int index = m_tabBar->count() - 1; index > targetIndex; --index) {
          closeTab(index);
        }
      } else {
        closeTab(targetIndex);
      }
      return true;
    }
    case GHOSTTY_ACTION_NEW_SPLIT:
      return tab != nullptr &&
             tab->newSplit(source, action.action.new_split) != nullptr;
    case GHOSTTY_ACTION_GOTO_SPLIT:
      return tab != nullptr && tab->focusSplit(action.action.goto_split);
    case GHOSTTY_ACTION_RESIZE_SPLIT:
      return tab != nullptr && tab->resizeSplit(action.action.resize_split);
    case GHOSTTY_ACTION_EQUALIZE_SPLITS:
      if (tab != nullptr) {
        tab->equalizeSplits();
        return true;
      }
      return false;
    case GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM:
      if (tab != nullptr) {
        tab->toggleZoom();
        return true;
      }
      return false;
    case GHOSTTY_ACTION_MOVE_TAB: {
      const int from = targetIndex;
      const int count = m_tabBar->count();
      if (from < 0 || count < 2) {
        return false;
      }
      int to = (from + static_cast<int>(action.action.move_tab.amount)) % count;
      if (to < 0) {
        to += count;
      }
      m_tabBar->moveTab(from, to);
      return true;
    }
    case GHOSTTY_ACTION_GOTO_TAB:
      if (const auto target = action.action.goto_tab;
          (target == GHOSTTY_GOTO_TAB_NEXT ||
           target == GHOSTTY_GOTO_TAB_PREVIOUS) &&
          source != nullptr && source->handlesCtrlTab() &&
          GhosttyApp::lastUsedTabOrder()) {
        return selectRecentTab(target == GHOSTTY_GOTO_TAB_NEXT);
      }
      return selectTab(static_cast<int>(action.action.goto_tab));
    case GHOSTTY_ACTION_TOGGLE_MAXIMIZE:
      isMaximized() ? showNormal() : showMaximized();
      return true;
    case GHOSTTY_ACTION_TOGGLE_FULLSCREEN:
      isFullScreen() ? showNormal() : showFullScreen();
      return true;
    case GHOSTTY_ACTION_TOGGLE_COMMAND_PALETTE:
      toggleCommandPalette(source);
      return true;
    case GHOSTTY_ACTION_TOGGLE_WINDOW_DECORATIONS: {
      const bool wasVisible = isVisible();
      const QRect previousGeometry = geometry();
      const Qt::WindowStates previousState = windowState();
      const bool frameless = windowFlags().testFlag(Qt::FramelessWindowHint);
      setWindowFlag(Qt::FramelessWindowHint, !frameless);
      setGeometry(previousGeometry);
      setWindowState(previousState);
      if (wasVisible) {
        show();
      }
      return true;
    }
    case GHOSTTY_ACTION_TOGGLE_VISIBILITY:
      if (isVisible()) {
        hide();
      } else {
        show();
        raise();
        activateWindow();
      }
      return true;
    case GHOSTTY_ACTION_FLOAT_WINDOW: {
      const auto mode = action.action.float_window;
      const bool current = windowFlags().testFlag(Qt::WindowStaysOnTopHint);
      const bool enabled = mode == GHOSTTY_FLOAT_WINDOW_TOGGLE
                               ? !current
                               : mode == GHOSTTY_FLOAT_WINDOW_ON;
      const bool wasVisible = isVisible();
      const QRect previousGeometry = geometry();
      const Qt::WindowStates previousState = windowState();
      setWindowFlag(Qt::WindowStaysOnTopHint, enabled);
      setGeometry(previousGeometry);
      setWindowState(previousState);
      if (wasVisible) {
        show();
      }
      return true;
    }
    case GHOSTTY_ACTION_TOGGLE_TAB_OVERVIEW: {
      toggleTabOverview();
      return true;
    }
    case GHOSTTY_ACTION_PRESENT_TERMINAL:
      if (tab == nullptr || !tab->present(source)) {
        return false;
      }
      m_tabBar->setCurrentIndex(targetIndex);
      show();
      raise();
      activateWindow();
      return true;
    case GHOSTTY_ACTION_RESET_WINDOW_SIZE: {
      const QSize size = property("qhosttyDefaultSize").toSize();
      resize(size.isValid() ? size : QSize(1000, 650));
      return true;
    }
    case GHOSTTY_ACTION_PROMPT_TITLE: {
      if (targetIndex < 0 || tab == nullptr) {
        return false;
      }
      const auto kind = action.action.prompt_title;
      bool accepted = false;
      QString current;
      if (kind == GHOSTTY_PROMPT_TITLE_TAB) {
        current = tab->title();
      } else if (kind == GHOSTTY_PROMPT_TITLE_WINDOW) {
        current = windowTitle();
      } else if (source != nullptr) {
        current = source->title();
      }
      const QString title =
          QInputDialog::getText(this, tr("Change title"), tr("Title:"),
                                QLineEdit::Normal, current, &accepted);
      if (accepted) {
        if (kind == GHOSTTY_PROMPT_TITLE_TAB) {
          tab->setTitleOverride(title);
        } else if (kind == GHOSTTY_PROMPT_TITLE_WINDOW) {
          m_titleOverride = title;
          updateWindowTitle();
        } else if (source != nullptr) {
          source->setTitle(title);
        }
      }
      return accepted;
    }
    case GHOSTTY_ACTION_SET_WINDOW_TITLE:
      m_titleOverride = QString::fromUtf8(action.action.set_title.title);
      updateWindowTitle();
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

bool MainWindow::canClose() const {
  for (int index = 0; index < m_stack->count(); ++index) {
    auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
    if (tab != nullptr && !tab->canClose()) {
      return false;
    }
  }
  return true;
}

void MainWindow::closeConfirmed() {
  setProperty("qhosttyCloseConfirmed", true);
  close();
}

void MainWindow::applyCloseTabFocus() {
  // QTabBar counts left and right by index. In a right-to-left layout the
  // tab bar is mirrored, so swap them to follow the tab bar as shown.
  const bool left =
      m_closeTabFocusLeft != (m_tabBar->layoutDirection() == Qt::RightToLeft);
  m_tabBar->setSelectionBehaviorOnRemove(left ? QTabBar::SelectLeftTab
                                              : QTabBar::SelectRightTab);
}

void MainWindow::changeEvent(QEvent* event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::LayoutDirectionChange) {
    applyCloseTabFocus();
  }
  // A new color scheme changes the tab colors.
  if (event->type() == QEvent::PaletteChange) {
    for (int index = 0; index < m_stack->count(); ++index) {
      if (auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index))) {
        updateTabColor(tab);
      }
    }
  }
  if (event->type() == QEvent::ActivationChange && isQuickTerminal() &&
      m_quickTerminalAutohide && isVisible() && !isActiveWindow()) {
    QTimer::singleShot(50, this, [this]() {
      if (isVisible() && !isActiveWindow()) {
        hide();
      }
    });
  }
}

void MainWindow::closeEvent(QCloseEvent* event) {
  if (isQuickTerminal() && !property("qhosttyCloseConfirmed").toBool() &&
      !property("qhosttyDestroyQuickTerminal").toBool()) {
    event->ignore();
    hide();
    return;
  }
  if (property("qhosttyCloseConfirmed").toBool() || canClose()) {
    if (!isQuickTerminal()) {
      m_app->saveSession(this);
    }
    event->accept();
  } else {
    event->ignore();
  }
}

TerminalTab* MainWindow::tabFor(TerminalWidget* terminal) const {
  QWidget* current = terminal;
  while (current != nullptr) {
    if (auto* tab = qobject_cast<TerminalTab*>(current)) {
      return tab;
    }
    current = current->parentWidget();
  }
  return nullptr;
}

void MainWindow::closeTab(int index) {
  if (index < 0 || index >= m_stack->count()) {
    return;
  }

  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr || !tab->canClose()) {
    return;
  }

  m_stack->removeWidget(tab);
  m_tabBar->removeTab(index);
  updateTabBarVisibility();
  tab->deleteLater();
  if (m_tabBar->count() == 0) {
    if (isQuickTerminal()) {
      setProperty("qhosttyDestroyQuickTerminal", true);
    }
    close();
  }
}

TerminalTab* MainWindow::takeTab(int index, QString* title) {
  if (index < 0 || index >= m_stack->count()) {
    return nullptr;
  }
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr) {
    return nullptr;
  }
  if (title != nullptr) {
    *title = m_tabBar->tabText(index);
  }
  m_stack->removeWidget(tab);
  m_tabBar->removeTab(index);
  updateTabBarVisibility();
  disconnect(tab, nullptr, this, nullptr);
  tab->setParent(nullptr);
  return tab;
}

void MainWindow::closeIfEmpty() {
  if (m_tabBar->count() != 0) {
    return;
  }
  if (isQuickTerminal()) {
    setProperty("qhosttyDestroyQuickTerminal", true);
  }
  close();
}

void MainWindow::detachTab(int index, std::optional<QPoint> position) {
  QString title;
  TerminalTab* tab = takeTab(index, &title);
  if (tab == nullptr) {
    return;
  }

  auto* detached = new MainWindow(m_app, nullptr, nullptr, false);
  detached->adoptTab(tab, title);
  detached->resize(size());
  if (position.has_value()) {
    detached->move(*position);
  }
  detached->show();
  closeIfEmpty();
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

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
  if (m_switchingRecentTabs) {
    const bool ctrlReleased =
        event->type() == QEvent::KeyRelease &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control;
    if (ctrlReleased || event->type() == QEvent::MouseButtonPress ||
        (event->type() == QEvent::WindowDeactivate && watched == this)) {
      finishRecentTabs();
    }
  }
  if (watched == centralWidget() && event->type() == QEvent::Resize &&
      m_tabOverview != nullptr) {
    m_tabOverview->setGeometry(centralWidget()->rect());
  }
  if (watched != m_tabBar) {
    return QMainWindow::eventFilter(watched, event);
  }

  switch (event->type()) {
    case QEvent::MouseButtonPress: {
      auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::MiddleButton) {
        m_middleClickedTab = m_tabBar->tabAt(mouse->position().toPoint());
      }
      m_tabDragIndex = mouse->button() == Qt::LeftButton
                           ? m_tabBar->tabAt(mouse->position().toPoint())
                           : -1;
      m_tabDragStart = mouse->position().toPoint();
      break;
    }
    case QEvent::MouseMove: {
      auto* mouse = static_cast<QMouseEvent*>(event);
      // Moving along the tab bar reorders tabs. Moving away from it starts
      // a drag to another window or to a new window.
      const int distance = std::abs(mouse->position().toPoint().y() -
                                    m_tabDragStart.y());
      if (m_tabDragIndex >= 0 && (mouse->buttons() & Qt::LeftButton) &&
          distance > m_tabBar->height()) {
        const int index = m_tabDragIndex;
        m_tabDragIndex = -1;
        // End the reorder drag of QTabBar first.
        QMouseEvent release(QEvent::MouseButtonRelease, mouse->position(),
                            mouse->globalPosition(), Qt::LeftButton,
                            Qt::NoButton, mouse->modifiers());
        QCoreApplication::sendEvent(m_tabBar, &release);
        startTabDrag(index);
        return true;
      }
      break;
    }
    case QEvent::MouseButtonRelease: {
      auto* mouse = static_cast<QMouseEvent*>(event);
      m_tabDragIndex = -1;
      if (mouse->button() == Qt::MiddleButton) {
        const int index = std::exchange(m_middleClickedTab, -1);
        if (index >= 0 &&
            index == m_tabBar->tabAt(mouse->position().toPoint())) {
          closeTab(index);
          return true;
        }
      }
      break;
    }
    case QEvent::MouseButtonDblClick: {
      auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton &&
          m_tabBar->tabAt(mouse->position().toPoint()) < 0 &&
          currentTab() != nullptr &&
          currentTab()->activeTerminal() != nullptr) {
        currentTab()->activeTerminal()->runBindingAction(
            QStringLiteral("new_tab"));
        return true;
      }
      break;
    }
    default:
      break;
  }
  return QMainWindow::eventFilter(watched, event);
}

void MainWindow::startTabDrag(int index) {
  auto* tab = qobject_cast<TerminalTab*>(m_stack->widget(index));
  if (tab == nullptr) {
    return;
  }

  auto* mime = new QMimeData();
  qhostty::setDragPointer(*mime, qhostty::tabMimeType, tab);
  auto* drag = new QDrag(this);
  drag->setMimeData(mime);
  drag->setPixmap(m_tabBar->grab(m_tabBar->tabRect(index)));

  const QPointer<TerminalTab> dragged = tab;
  if (drag->exec(Qt::MoveAction) == Qt::IgnoreAction && dragged != nullptr &&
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

  QString title;
  tab = source->takeTab(source->m_stack->indexOf(tab), &title);
  const int index = m_tabBar->isVisible()
                        ? m_tabBar->tabAt(m_tabBar->mapFrom(
                              this, event->position().toPoint()))
                        : -1;
  adoptTab(tab, title);
  if (index >= 0) {
    m_tabBar->moveTab(m_tabBar->currentIndex(), index);
  }
  activateWindow();
}

void MainWindow::connectTab(TerminalTab* tab) {
  disconnect(tab, nullptr, this, nullptr);
  connect(tab, &TerminalTab::titleChanged, this,
          [this, tab](const QString& title) { updateTabTitle(tab, title); });
  connect(tab, &TerminalTab::colorRoleChanged, this,
          [this, tab]() { updateTabColor(tab); });
  connect(tab, &TerminalTab::outputAlertChanged, this,
          [this, tab]() { updateTabColor(tab); });
  connect(tab, &TerminalTab::closeRequested, this,
          [this](TerminalTab* page) { closeTab(m_stack->indexOf(page)); });
  connect(tab, &TerminalTab::configChanged, this, &MainWindow::applyConfig);
  connect(tab, &TerminalTab::newTabRequested, this,
          [this](TerminalWidget* terminal) {
            if (TerminalTab* moved =
                    TerminalTab::moveToNewTab(m_app, terminal, m_stack)) {
              adoptTab(moved, moved->title());
            }
          });
  connect(tab, &TerminalTab::emptied, this, [this](TerminalTab* page) {
    // The last split moved to another tab.
    if (TerminalTab* taken = takeTab(m_stack->indexOf(page), nullptr)) {
      taken->deleteLater();
    }
    closeIfEmpty();
  });
}

namespace {
QIcon colorIcon(const QColor& color) {
  QPixmap pixmap(16, 16);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(color);
  painter.drawEllipse(QRectF(2, 2, 12, 12));
  return QIcon(pixmap);
}
}  // namespace

void MainWindow::addTabColorMenu(QMenu* menu, TerminalTab* tab) {
  if (tab == nullptr) {
    return;
  }
  QMenu* colors = menu->addMenu(tr("Color"));
  const QPointer<TerminalTab> target = tab;
  QAction* none = colors->addAction(tr("None"));
  none->setCheckable(true);
  none->setChecked(tab->colorRole().isEmpty());
  connect(none, &QAction::triggered, this, [target]() {
    if (target != nullptr) {
      target->setColorRole(QString());
    }
  });
  colors->addSeparator();
  for (const qhostty::TabColorRole& role : qhostty::tabColorRoles()) {
    QAction* action = colors->addAction(
        colorIcon(qhostty::tabColor(role.id)), role.label);
    action->setCheckable(true);
    action->setChecked(tab->colorRole() == role.id);
    connect(action, &QAction::triggered, this, [target, id = role.id]() {
      if (target != nullptr) {
        target->setColorRole(id);
      }
    });
  }
}

void MainWindow::updateTabColor(TerminalTab* tab) {
  const int index = m_stack->indexOf(tab);
  if (index >= 0) {
    const QColor color = qhostty::tabColor(tab->colorRole());
    m_tabBar->setTabIcon(index, color.isValid() ? colorIcon(color) : QIcon());
    m_tabBar->setTabTextColor(
        index, tab->outputAlert() ? qhostty::tabAlertColor() : QColor());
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
  if (config == nullptr) {
    return;
  }

  const char* decoration = nullptr;
  ghostty_config_get(config, static_cast<void*>(&decoration),
                     "window-decoration", std::strlen("window-decoration"));
  if (decoration != nullptr && std::strcmp(decoration, "none") == 0) {
    setWindowFlag(Qt::FramelessWindowHint, true);
  }

  bool maximize = false;
  ghostty_config_get(config, &maximize, "maximize", std::strlen("maximize"));
  const char* fullscreen = nullptr;
  ghostty_config_get(config, static_cast<void*>(&fullscreen), "fullscreen",
                     std::strlen("fullscreen"));
  if (fullscreen != nullptr && std::strcmp(fullscreen, "false") != 0) {
    setWindowState(windowState() | Qt::WindowFullScreen);
  } else if (maximize) {
    setWindowState(windowState() | Qt::WindowMaximized);
  }

  // The terminal sets the configured title later. Set it now so that the
  // window has it when it appears.
  const char* title = nullptr;
  if (ghostty_config_get(config, static_cast<void*>(&title), "title",
                         std::strlen("title")) &&
      title != nullptr && title[0] != '\0') {
    setWindowTitle(QString::fromUtf8(title));
  }
}

void MainWindow::showToast(const QString& message) {
  if (m_toast == nullptr) {
    m_toast = new QLabel(centralWidget());
    m_toast->setObjectName(QStringLiteral("qhostty-toast"));
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_toast->setStyleSheet(QStringLiteral(
        "#qhostty-toast { background: rgba(32, 32, 32, 220); color: white; "
        "border-radius: 8px; padding: 8px 16px; }"));
    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);
  }

  m_toast->setText(message);
  m_toast->adjustSize();
  const QWidget* area = centralWidget();
  m_toast->move((area->width() - m_toast->width()) / 2,
                area->height() - m_toast->height() - 24);
  m_toast->show();
  m_toast->raise();
  m_toastTimer->start(3000);
}

void MainWindow::updateWindowTitle() {
  TerminalTab* tab = currentTab();
  QString title = m_titleOverride;
  if (title.isEmpty() && tab != nullptr) {
    title = tab->title();
  }

  // GTK Ghostty shows window-subtitle below the title. Qt windows have no
  // subtitle, so it follows the title.
  const char* subtitle = nullptr;
  ghostty_config_get(m_app->config(), static_cast<void*>(&subtitle),
                     "window-subtitle", std::strlen("window-subtitle"));
  const TerminalWidget* terminal =
      tab == nullptr ? nullptr : tab->activeTerminal();
  if (subtitle != nullptr &&
      std::strcmp(subtitle, "working-directory") == 0 &&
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
  // Programs cannot resize a terminal in a split.
  if (tab == nullptr || terminal == nullptr || tab->terminals().size() != 1 ||
      isFullScreen() || isMaximized()) {
    return false;
  }

  const int width = size.width > 0 ? static_cast<int>(size.width)
                                   : terminal->width();
  const int height = size.height > 0 ? static_cast<int>(size.height)
                                     : terminal->height();
  resize(this->size() + QSize(width - terminal->width(),
                              height - terminal->height()));
  return true;
}

void MainWindow::updateTabBarVisibility() {
  const bool visible =
      m_tabBarVisibility == TabBarVisibility::Always ||
      (m_tabBarVisibility == TabBarVisibility::Auto && m_tabBar->count() > 1);
  m_tabBar->setVisible(visible);
}

void MainWindow::toggleTabOverview() {
  if (m_tabOverview != nullptr) {
    m_tabOverview->close();
    return;
  }

  QList<TabOverview::Tab> tabs;
  for (int index = 0; index < m_stack->count(); ++index) {
    tabs.append({m_tabBar->tabText(index), m_stack->widget(index)->grab()});
  }
  m_tabOverview =
      new TabOverview(tabs, m_tabBar->currentIndex(), centralWidget());
  m_tabOverview->setGeometry(centralWidget()->rect());
  centralWidget()->installEventFilter(this);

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
  connect(m_tabOverview, &TabOverview::closed, this, [this]() {
    centralWidget()->removeEventFilter(this);
    if (TerminalTab* tab = currentTab();
        tab != nullptr && tab->activeTerminal() != nullptr) {
      tab->activeTerminal()->setFocus(Qt::OtherFocusReason);
    }
  });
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
      findChildren<TerminalWidget*>(Qt::FindChildrenRecursively), this);
  m_commandPalette->show();
  const QPoint center = mapToGlobal(rect().center());
  m_commandPalette->move(center - m_commandPalette->rect().center());
  m_commandPalette->raise();
  m_commandPalette->activateWindow();
}

void MainWindow::updateRecentTabs() {
  m_recentTabs.removeIf([this](const QWidget* tab) {
    return m_stack->indexOf(const_cast<QWidget*>(tab)) < 0;
  });
  // The order stays while Ctrl+Tab goes through the tabs.
  if (m_switchingRecentTabs || m_stack->currentWidget() == nullptr) {
    return;
  }
  m_recentTabs.removeAll(m_stack->currentWidget());
  m_recentTabs.prepend(m_stack->currentWidget());
}

bool MainWindow::selectRecentTab(bool forward) {
  updateRecentTabs();
  // Tabs that were never selected come last.
  for (int index = 0; index < m_stack->count(); ++index) {
    if (!m_recentTabs.contains(m_stack->widget(index))) {
      m_recentTabs.append(m_stack->widget(index));
    }
  }
  const qsizetype count = m_recentTabs.size();
  if (count < 2) {
    return false;
  }
  if (!m_switchingRecentTabs) {
    m_switchingRecentTabs = true;
    // The release of Ctrl can go to any widget.
    qApp->installEventFilter(this);
  }
  const qsizetype current = m_recentTabs.indexOf(m_stack->currentWidget());
  const qsizetype next = (current + (forward ? 1 : count - 1)) % count;
  m_tabBar->setCurrentIndex(
      m_stack->indexOf(const_cast<QWidget*>(m_recentTabs.at(next))));
  return true;
}

void MainWindow::finishRecentTabs() {
  if (m_switchingRecentTabs) {
    m_switchingRecentTabs = false;
    qApp->removeEventFilter(this);
    updateRecentTabs();
  }
}

bool MainWindow::selectTab(int value) {
  const int count = m_tabBar->count();
  if (count == 0) {
    return false;
  }

  int index = 0;
  if (value == GHOSTTY_GOTO_TAB_PREVIOUS) {
    index = (m_tabBar->currentIndex() - 1 + count) % count;
  } else if (value == GHOSTTY_GOTO_TAB_NEXT) {
    index = (m_tabBar->currentIndex() + 1) % count;
  } else if (value == GHOSTTY_GOTO_TAB_LAST) {
    index = count - 1;
  } else {
    if (value <= 0) {
      return false;
    }
    index = std::min(value - 1, count - 1);
  }

  if (index == m_tabBar->currentIndex()) {
    return false;
  }
  m_tabBar->setCurrentIndex(index);
  return true;
}
