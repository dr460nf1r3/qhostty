#include "EmbeddedTabs.h"

#include "GhosttyApp.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QTabBar>

#include <algorithm>
#include <utility>

#include <unistd.h>

namespace {

QString shellQuote(QString value) {
  value.replace(u'\'', QStringLiteral("'\\''"));
  return u'\'' + value + u'\'';
}

QByteArray readProcess(int pid, const char* name) {
  QFile file(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(name)));
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int parentPid(int pid) {
  // "pid (name) state ppid …", and the name can contain anything.
  const QByteArray stat = readProcess(pid, "stat");
  return stat.mid(stat.lastIndexOf(')') + 2).split(' ').value(1).toInt();
}

}  // namespace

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
  QString command = shellQuote(program);
  // As in execv, the first argument is the name of the program.
  for (const QString& argument : arguments.mid(1)) {
    command += u' ' + shellQuote(argument);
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
  if (terminal == nullptr || terminal->surface() == nullptr) {
    return 0;
  }
  const auto foreground =
      static_cast<pid_t>(ghostty_surface_foreground_pid(terminal->surface()));
  if (foreground <= 0) {
    return 0;
  }
  // The shell leads the session of the terminal, or is a child of the
  // "sh -c" with which Ghostty starts it.
  const int leader = std::max(getsid(foreground), 0);
  if (readProcess(leader, "cmdline").split('\0').value(1) != "-c") {
    return leader;
  }
  for (int pid = foreground; pid > 1 && pid != leader;) {
    const int parent = parentPid(pid);
    if (parent == leader) {
      return pid;
    }
    pid = parent;
  }
  return leader;
}

int EmbeddedTabs::foregroundPid() const {
  const int shell = shellPid();
  if (shell == 0) {
    return -1;
  }
  const auto foreground = static_cast<int>(
      ghostty_surface_foreground_pid(currentTerminal()->surface()));
  return foreground <= 0 || foreground == shell ? -1 : foreground;
}

QString EmbeddedTabs::foregroundName() const {
  const int pid = foregroundPid();
  if (pid < 0) {
    return {};
  }
  return QString::fromLocal8Bit(readProcess(pid, "comm")).trimmed();
}

QString EmbeddedTabs::workingDirectory() const {
  // Also right without the shell integration.
  if (const int pid = shellPid(); pid > 0) {
    const QString directory =
        QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid)).symLinkTarget();
    if (!directory.isEmpty()) {
      return directory;
    }
  }
  const TerminalWidget* terminal = currentTerminal();
  return terminal == nullptr ? QString() : terminal->workingDirectory();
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
      for (int other = count() - 1; other >= first; --other) {
        if (widget(other) != tab) {
          closeTerminalTab(qobject_cast<TerminalTab*>(widget(other)));
        }
      }
      return true;
    }
    case GHOSTTY_ACTION_GOTO_TAB: {
      const int target =
          TerminalTab::targetIndex(static_cast<int>(action.action.goto_tab),
                                   currentIndex(), count());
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
      const int target =
          (index + static_cast<int>(action.action.move_tab.amount)) % count();
      tabBar()->moveTab(index, target < 0 ? target + count() : target);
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
          &EmbeddedTabs::closeTerminalTab);
  connect(tab, &TerminalTab::newTabRequested, this,
          [this](TerminalWidget* terminal) {
            if (TerminalTab* moved = TerminalTab::moveToNewTab(
                    m_app.get(), terminal, this)) {
              addTerminalTab(moved);
            }
          });
  // The last split moved to another tab.
  connect(tab, &TerminalTab::emptied, this, [this](TerminalTab* page) {
    removeTab(indexOf(page));
    page->deleteLater();
    closeIfEmpty();
  });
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
  if (indexOf(tab) < 0 || !tab->canClose()) {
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
