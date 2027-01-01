#include "EmbeddedTabs.h"

#include "ConfigReader.h"
#include "DropText.h"
#include "GhosttyApp.h"
#include "OutputMonitor.h"
#include "PanelBackground.h"
#include "TabColors.h"
#include "TerminalProcess.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"
#include "TextLimit.h"

#include <QApplication>
#include <QSignalBlocker>
#include <QTabBar>
#include <QWindow>

#include <utility>

EmbeddedTabs::EmbeddedTabs(std::shared_ptr<GhosttyApp> app, const QWidget* host)
    : m_app(std::move(app)),
      m_tabSet(m_app.get(), this, this),
      m_background(new PanelBackground(this)) {
  setDocumentMode(true);
  setTabBarAutoHide(true);
  setTabsClosable(true);
  setMovable(true);
  tabBar()->setFocusPolicy(Qt::NoFocus);
  connect(this, &QTabWidget::currentChanged, this,
          &EmbeddedTabs::updateCurrentTab);
  connect(this, &QTabWidget::tabCloseRequested, this,
          [this](int index) { m_tabSet.close(tabs().value(index)); });
  addTerminalTab(new TerminalTab(m_app.get(), nullptr),
                 host != nullptr ? host : this);
  currentWidget()->setFocus(Qt::OtherFocusReason);
  m_background->applyConfig(m_app->config());
}

EmbeddedTabs::~EmbeddedTabs() {
  // The terminals must go before the app.
  disconnect(this, nullptr, this, nullptr);
  // It uses the window of the host.
  delete std::exchange(m_background, nullptr);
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
  openNewTab({.directory = directory, .context = GHOSTTY_SURFACE_CONTEXT_TAB});
}

void EmbeddedTabs::openInheritedTab() {
  m_tabSet.openInheritedTab(currentTerminal());
}

void EmbeddedTabs::openNewTab(const qhostty::TerminalStart& start) {
  addTerminalTab(new TerminalTab(m_app.get(), nullptr, start), this);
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

QString EmbeddedTabs::currentTitle() const {
  const auto* tab = qobject_cast<TerminalTab*>(currentWidget());
  return tab == nullptr ? QString() : tab->title();
}

bool EmbeddedTabs::inheritsWorkingDirectory() const {
  return qhostty::configValue<bool>(m_app->config(),
                                    "tab-inherit-working-directory")
      .value_or(true);
}

bool EmbeddedTabs::hasBlur() const {
  return m_background->hasBlur();
}

void EmbeddedTabs::setMonitored(Notifications::Event event, bool enabled) {
  const QList<TerminalWidget*> terminals = findChildren<TerminalWidget*>();
  if (event == Notifications::Event::Activity) {
    m_activityMonitored = enabled;
    for (const TerminalWidget* terminal : terminals) {
      terminal->outputMonitor()->setActivityEnabled(enabled);
    }
  } else if (event == Notifications::Event::Silence) {
    m_silenceMonitored = enabled;
    for (const TerminalWidget* terminal : terminals) {
      terminal->outputMonitor()->setSilenceEnabled(enabled);
    }
  }
}

bool EmbeddedTabs::forwardAlert(Notifications::Event event) {
  if (event == Notifications::Event::Activity && m_activityMonitored) {
    emit activityDetected();
    return true;
  }
  if (event == Notifications::Event::Silence && m_silenceMonitored) {
    emit silenceDetected();
    return true;
  }
  return false;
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
  // A closed tab stays inside until Qt deletes it.
  if (indexOf(TerminalTab::tabOf(source)) < 0) {
    return std::nullopt;
  }
  const std::optional<bool> result = m_tabSet.handleAction(source, action);
  if (action.tag == GHOSTTY_ACTION_NEW_SPLIT) {
    applyMonitors();
  }
  return result;
}

QList<TerminalTab*> EmbeddedTabs::tabs() const {
  QList<TerminalTab*> result;
  for (int index = 0; index < count(); ++index) {
    result.append(qobject_cast<TerminalTab*>(widget(index)));
  }
  return result;
}

int EmbeddedTabs::currentTabIndex() const {
  return currentIndex();
}

void EmbeddedTabs::setCurrentTab(int index) {
  setCurrentIndex(index);
}

void EmbeddedTabs::moveTab(int from, int to) {
  tabBar()->moveTab(from, to);
}

void EmbeddedTabs::moveToNewTab(TerminalWidget* terminal) {
  if (TerminalTab* moved =
          TerminalTab::moveToNewTab(m_app.get(), terminal, nullptr)) {
    addTerminalTab(moved, this);
  }
}

void EmbeddedTabs::presentCurrentTab() {
  window()->raise();
  window()->activateWindow();
  // The focus can be in another part of the host.
  currentWidget()->setFocus(Qt::OtherFocusReason);
}

bool EmbeddedTabs::overridesShortcut(QKeyEvent* event) {
  bool override = true;
  emit shortcutOverride(event, override);
  return override;
}

void EmbeddedTabs::addTerminalTab(TerminalTab* tab, const QWidget* host) {
  m_tabSet.attach(tab);
  connect(tab, &TerminalTab::configChanged, tab, &TerminalTab::applyConfig);
  connect(tab, &TerminalTab::configChanged, m_background,
          &PanelBackground::applyConfig);
  connect(tab, &TerminalTab::workingDirectoryChanged, this,
          [this, tab](const QString& directory) {
            if (tab == currentWidget()) {
              emit workingDirectoryChanged(directory);
            }
          });
  connect(tab, &TerminalTab::markChanged, this,
          [this, tab] { updateTabStatus(indexOf(tab)); });
  // The first OpenGL widget makes Qt recreate its native window. If that is the
  // window of the host, it flickers, and the show event makes Dolphin create a
  // second part. So the tab gets its own window before it gets a parent.
  // PanelBackground removes it if the terminal is transparent.
  Q_ASSERT(tab->parentWidget() == nullptr);
  const QWindow* window = host->window()->windowHandle();
  if (window == nullptr || window->surfaceType() != QSurface::OpenGLSurface) {
    tab->setAttribute(Qt::WA_DontCreateNativeAncestors);
    tab->setAttribute(Qt::WA_NativeWindow);
  }
  const bool focused = hasFocusInside();
  // Else Qt also gives each later tab a native window.
  constexpr auto noNativeSiblings = Qt::AA_DontCreateNativeWidgetSiblings;
  const bool hadAttribute = QCoreApplication::testAttribute(noNativeSiblings);
  QCoreApplication::setAttribute(noNativeSiblings);
  const bool atEnd =
      qhostty::configText(m_app->config(), "window-new-tab-position") == "end";
  const int index =
      insertTab(atEnd ? count() : currentIndex() + 1, tab, QString());
  QCoreApplication::setAttribute(noNativeSiblings, hadAttribute);
  setTabTitle(index, tab->title());
  setCurrentIndex(index);
  updateCurrentTab();
  applyMonitors();
  if (focused) {
    tab->setFocus(Qt::OtherFocusReason);
  }
}

bool EmbeddedTabs::hasNativeTabs() const {
  for (int index = 0; index < count(); ++index) {
    if (widget(index)->testAttribute(Qt::WA_NativeWindow)) {
      return true;
    }
  }
  return false;
}

void EmbeddedTabs::mergeNativeTabs() {
  const QPointer<QWidget> focus =
      hasFocusInside() ? QApplication::focusWidget() : nullptr;
  const int current = currentIndex();
  {
    const QSignalBlocker blocker(this);
    QList<QWidget*> tabs;
    while (count() > 0) {
      tabs.append(widget(0));
      removeTab(0);
    }
    for (QWidget* tab : std::as_const(tabs)) {
      // Qt removes the native window when a window becomes a child.
      tab->setParent(nullptr);
      tab->setAttribute(Qt::WA_NativeWindow, false);
      auto* page = qobject_cast<TerminalTab*>(tab);
      setTabTitle(addTab(page, QString()), page->title());
    }
    setCurrentIndex(current);
  }
  updateCurrentTab();
  if (focus != nullptr) {
    focus->setFocus(Qt::OtherFocusReason);
  }
}

void EmbeddedTabs::discardTab(TerminalTab* tab) {
  const bool focused = hasFocusInside();
  removeTab(indexOf(tab));
  tab->deleteLater();
  if (focused && currentWidget() != nullptr) {
    currentWidget()->setFocus(Qt::OtherFocusReason);
  }
}

void EmbeddedTabs::closeEmpty() {
  emit lastTabClosed();
}

void EmbeddedTabs::setTabTitle(int index, const QString& title) {
  QString text = title;
  setTabText(index, text.replace(u'&', QStringLiteral("&&")));
  updateTabStatus(index);
  if (index == currentIndex()) {
    emit currentTitleChanged(title);
  }
}

void EmbeddedTabs::updateTabStatus(int index) {
  const auto* tab = qobject_cast<TerminalTab*>(widget(index));
  if (tab == nullptr) {
    return;
  }
  const QIcon icon = qhostty::statusIcon(tab->commandStatus());
  if (!icon.isNull() || !tabIcon(index).isNull()) {
    setTabIcon(index, icon);
  }
  // Screen readers read this instead of the icon.
  const QString status = tab->statusText();
  setTabToolTip(index, qhostty::plainToolTip(
                           status.isEmpty() ? tab->title()
                                            : tab->title() + u'\n' + status));
}

bool EmbeddedTabs::hasFocusInside() const {
  const QWidget* focus = QApplication::focusWidget();
  return focus != nullptr && (focus == this || isAncestorOf(focus));
}

void EmbeddedTabs::updateCurrentTab() {
  setFocusProxy(currentWidget());
  m_background->scheduleUpdate();
  emit currentTitleChanged(currentTitle());
}

void EmbeddedTabs::applyMonitors() {
  for (const TerminalWidget* terminal : findChildren<TerminalWidget*>()) {
    if (m_activityMonitored) {
      terminal->outputMonitor()->setActivityEnabled(true);
    }
    if (m_silenceMonitored) {
      terminal->outputMonitor()->setSilenceEnabled(true);
    }
  }
}

TerminalWidget* EmbeddedTabs::currentTerminal() const {
  const auto* tab = qobject_cast<TerminalTab*>(currentWidget());
  return tab == nullptr ? nullptr : tab->activeTerminal();
}
