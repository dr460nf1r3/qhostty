#include "EmbeddedTabs.h"

#include "DropText.h"
#include "GhosttyApp.h"
#include "TerminalProcess.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QApplication>
#include <QTabBar>

#include <algorithm>
#include <utility>

EmbeddedTabs::EmbeddedTabs(std::shared_ptr<GhosttyApp> app, QWidget* parent)
    : QTabWidget(parent), m_app(std::move(app)) {
  setDocumentMode(true);
  setTabBarAutoHide(true);
  setTabsClosable(true);
  setMovable(true);
  tabBar()->setFocusPolicy(Qt::NoFocus);
  connect(this, &QTabWidget::currentChanged, this,
          &EmbeddedTabs::updateFocusProxy);
  connect(this, &QTabWidget::tabCloseRequested, this, [this](int index) {
    closeTerminalTab(qobject_cast<TerminalTab*>(widget(index)));
  });
  // The first OpenGL widget of a visible window makes Qt recreate the window.
  // The host would get a show event while it creates the part, and create a
  // second one. So the terminal waits outside of the window.
  auto* placeholder = new QWidget(this);
  placeholder->setFocusPolicy(Qt::StrongFocus);
  addTab(placeholder, QString());
  m_first = new TerminalTab(m_app.get(), nullptr);
  QMetaObject::invokeMethod(this, &EmbeddedTabs::placeFirstTab,
                            Qt::QueuedConnection);
}

void EmbeddedTabs::placeFirstTab() {
  if (m_first == nullptr) {
    return;
  }
  TerminalTab* tab = std::exchange(m_first, nullptr);
  QWidget* placeholder = widget(0);
  // Kate stores the folder of a tab there.
  for (const QByteArray& name : placeholder->dynamicPropertyNames()) {
    tab->setProperty(name.constData(), placeholder->property(name.constData()));
  }
  const bool focused = hasFocusInside();
  removeTab(0);
  placeholder->deleteLater();
  addTerminalTab(tab);
  if (focused) {
    tab->setFocus(Qt::OtherFocusReason);
  }
}

EmbeddedTabs::~EmbeddedTabs() {
  // The terminals must go before the app.
  disconnect(this, nullptr, this, nullptr);
  delete m_first;
  qDeleteAll(findChildren<TerminalTab*>());
}

EmbeddedTabs* EmbeddedTabs::of(const QWidget* terminal) {
  for (QWidget* parent = terminal != nullptr ? terminal->parentWidget()
                                             : nullptr;
       parent != nullptr; parent = parent->parentWidget()) {
    if (auto* tabs = qobject_cast<EmbeddedTabs*>(parent)) {
      return tabs;
    }
  }
  return nullptr;
}

void EmbeddedTabs::showShell(const QString& directory) {
  if (TerminalWidget* terminal = currentTerminal()) {
    terminal->setStart(directory, {});
  }
}

void EmbeddedTabs::startProgram(const QString& program,
                                const QStringList& arguments) {
  QString command = ghosttyShellQuote(program);
  // As in execv, the first argument is the name of the program.
  for (const QString& argument : arguments.mid(1)) {
    command += u' ' + ghosttyShellQuote(argument);
  }
  if (TerminalWidget* terminal = currentTerminal()) {
    terminal->setStart({}, command);
  }
}

void EmbeddedTabs::openTab(const QString& directory) {
  const QByteArray path = directory.toUtf8();
  ghostty_surface_config_s config = ghostty_surface_config_new();
  config.context = GHOSTTY_SURFACE_CONTEXT_TAB;
  if (!path.isEmpty()) {
    config.working_directory = path.constData();
  }
  openTab(config);
}

void EmbeddedTabs::openInheritedTab() {
  TerminalWidget* source = currentTerminal();
  if (source == nullptr) {
    openTab(QString());
    return;
  }
  ghostty_surface_config_s config =
      source->inheritedConfig(GHOSTTY_SURFACE_CONTEXT_TAB);
  openTab(config);
  source->freeInheritedConfig(config);
}

void EmbeddedTabs::openTab(const ghostty_surface_config_s& config) {
  placeFirstTab();
  addTerminalTab(new TerminalTab(m_app.get(), this, &config));
}

void EmbeddedTabs::sendInput(const QString& text) {
  if (TerminalWidget* terminal = currentTerminal()) {
    terminal->writeInput(text);
  }
}

int EmbeddedTabs::shellPid() const {
  const TerminalWidget* terminal = currentTerminal();
  return terminal == nullptr ? 0 : qhostty::shellPid(terminal->surface());
}

int EmbeddedTabs::foregroundPid() const {
  const TerminalWidget* terminal = currentTerminal();
  // -1 is the value of the KParts interface.
  return terminal == nullptr
             ? -1
             : qhostty::commandPid(terminal->surface()).value_or(-1);
}

QString EmbeddedTabs::foregroundName() const {
  const int pid = foregroundPid();
  return pid < 0 ? QString() : qhostty::processName(pid);
}

QString EmbeddedTabs::workingDirectory() const {
  const TerminalWidget* terminal = currentTerminal();
  return terminal == nullptr ? QString() : terminal->currentDirectory();
}

void EmbeddedTabs::setHostActions(const QList<QAction*>& actions) {
  m_hostActions = {actions.cbegin(), actions.cend()};
}

QList<QAction*> EmbeddedTabs::hostActions() const {
  QList<QAction*> result;
  for (const QPointer<QAction>& action : m_hostActions) {
    if (action != nullptr) {
      result.append(action);
    }
  }
  return result;
}

std::optional<bool> EmbeddedTabs::handleAction(TerminalWidget* source,
                                               const ghostty_action_s& action) {
  TerminalTab* tab = TerminalTab::tabOf(source);
  const int index = indexOf(tab);
  if (index < 0) {
    return std::nullopt;
  }
  if (const std::optional<bool> result = tab->handleAction(source, action)) {
    return result;
  }
  switch (action.tag) {
    case GHOSTTY_ACTION_NEW_TAB:
      openInheritedTab();
      return true;
    case GHOSTTY_ACTION_CLOSE_TAB: {
      const auto mode = action.action.close_tab_mode;
      if (mode != GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER &&
          mode != GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT) {
        closeTerminalTab(tab);
        return true;
      }
      const int first =
          mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT ? index + 1 : 0;
      // More tabs can close during each question.
      QList<QPointer<TerminalTab>> others;
      for (int other = count() - 1; other >= first; --other) {
        if (widget(other) != tab) {
          others.append(qobject_cast<TerminalTab*>(widget(other)));
        }
      }
      const QPointer<EmbeddedTabs> self = this;
      for (const QPointer<TerminalTab>& other : others) {
        if (self != nullptr && other != nullptr) {
          closeTerminalTab(other);
        }
      }
      return true;
    }
    case GHOSTTY_ACTION_GOTO_TAB: {
      const int target = TerminalTab::targetIndex(
          static_cast<int>(action.action.goto_tab), currentIndex(), count());
      if (target < 0 || target == currentIndex()) {
        return false;
      }
      setCurrentIndex(target);
      return true;
    }
    case GHOSTTY_ACTION_MOVE_TAB: {
      if (count() < 2) {
        return false;
      }
      tabBar()->moveTab(
          index,
          TerminalTab::movedIndex(
              index, static_cast<int>(action.action.move_tab.amount), count()));
      return true;
    }
    case GHOSTTY_ACTION_PRESENT_TERMINAL:
      setCurrentIndex(index);
      tab->present(source);
      window()->raise();
      window()->activateWindow();
      return true;
    // These need a window of Qhostty.
    case GHOSTTY_ACTION_CLOSE_WINDOW:
    case GHOSTTY_ACTION_FLOAT_WINDOW:
    case GHOSTTY_ACTION_MOVE_TAB_TO_NEW_WINDOW:
    case GHOSTTY_ACTION_PROMPT_TITLE:
    case GHOSTTY_ACTION_RESET_WINDOW_SIZE:
    case GHOSTTY_ACTION_RESIZE_WINDOW:
    case GHOSTTY_ACTION_SET_WINDOW_TITLE:
    case GHOSTTY_ACTION_TOGGLE_COMMAND_PALETTE:
    case GHOSTTY_ACTION_TOGGLE_FULLSCREEN:
    case GHOSTTY_ACTION_TOGGLE_MAXIMIZE:
    case GHOSTTY_ACTION_TOGGLE_TAB_OVERVIEW:
    case GHOSTTY_ACTION_TOGGLE_WINDOW_DECORATIONS:
      return false;
    default:
      return std::nullopt;
  }
}

bool EmbeddedTabs::overridesShortcut(QKeyEvent* event) {
  bool override = true;
  emit shortcutOverride(event, override);
  return override;
}

void EmbeddedTabs::addTerminalTab(TerminalTab* tab) {
  connect(tab, &TerminalTab::titleChanged, this,
          [this, tab](const QString& title) { setTitle(tab, title); });
  connect(tab, &TerminalTab::closeRequested, this,
          &EmbeddedTabs::removeTerminalTab);
  connect(tab, &TerminalTab::configChanged, tab, &TerminalTab::applyConfig);
  connect(tab, &TerminalTab::newTabRequested, this,
          [this](TerminalWidget* terminal) {
            if (TerminalTab* moved =
                    TerminalTab::moveToNewTab(m_app.get(), terminal, this)) {
              addTerminalTab(moved);
            }
          });
  // The last split moved to another tab.
  connect(tab, &TerminalTab::emptied, this,
          [this](TerminalTab* page) { removeTerminalTab(page); });
  connect(tab, &TerminalTab::workingDirectoryChanged, this,
          [this, tab](const QString& directory) {
            if (tab == currentWidget()) {
              emit workingDirectoryChanged(directory);
            }
          });
  const bool focused = hasFocusInside();
  const int index = insertTab(currentIndex() + 1, tab, QString());
  setTitle(tab, tab->title());
  setCurrentIndex(index);
  updateFocusProxy();
  if (focused) {
    tab->setFocus(Qt::OtherFocusReason);
  }
}

void EmbeddedTabs::closeTerminalTab(TerminalTab* tab) {
  const QPointer<EmbeddedTabs> self = this;
  // During the question, the host can delete the tabs.
  if (indexOf(tab) >= 0 && tab->canClose() && self != nullptr) {
    removeTerminalTab(tab);
  }
}

void EmbeddedTabs::removeTerminalTab(TerminalTab* tab) {
  if (indexOf(tab) < 0) {
    return;
  }
  const bool focused = hasFocusInside();
  removeTab(indexOf(tab));
  tab->deleteLater();
  if (focused && currentWidget() != nullptr) {
    currentWidget()->setFocus(Qt::OtherFocusReason);
  }
  closeIfEmpty();
}

void EmbeddedTabs::closeIfEmpty() {
  if (count() == 0) {
    emit lastTabClosed();
  }
}

void EmbeddedTabs::setTitle(TerminalTab* tab, const QString& title) {
  const int index = indexOf(tab);
  if (index < 0) {
    return;
  }
  QString text = title;
  setTabText(index, text.replace(u'&', QStringLiteral("&&")));
  setTabToolTip(index, title);
}

bool EmbeddedTabs::hasFocusInside() const {
  const QWidget* focus = QApplication::focusWidget();
  return focus != nullptr && (focus == this || isAncestorOf(focus));
}

void EmbeddedTabs::updateFocusProxy() {
  setFocusProxy(currentWidget());
}

TerminalWidget* EmbeddedTabs::currentTerminal() const {
  const auto* tab = m_first != nullptr
                        ? m_first
                        : qobject_cast<TerminalTab*>(currentWidget());
  return tab == nullptr ? nullptr : tab->activeTerminal();
}
