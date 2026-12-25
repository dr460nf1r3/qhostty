#include "TerminalTab.h"

#include "ClosedItems.h"
#include "ConfigReader.h"
#include "DragMime.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "OutputMonitor.h"
#include "SplitAlgorithms.h"
#include "SplitPane.h"
#include "TabColorRules.h"
#include "TerminalProcess.h"
#include "TerminalWidget.h"

#include <QBoxLayout>
#include <QDrag>
#include <QFileInfo>
#include <QJsonArray>
#include <QMimeData>
#include <QPointer>
#include <QSplitter>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <memory>

using namespace std::chrono_literals;

namespace {
constexpr int maximumPreviewWidth = 240;
// The shell sets the title just before it starts a program.
constexpr auto placeDelay = 300ms;
// Programs such as ssh and sudo can start and end without a new title.
constexpr auto placeInterval = 2s;
}  // namespace

TerminalTab::TerminalTab(GhosttyApp* app,
                         QWidget* parent,
                         const ghostty_surface_config_s* baseConfig,
                         const qhostty::OwnConfigPointer& ownConfig)
    : TerminalTab(
          app,
          parent,
          static_cast<QWidget*>(new SplitPane(
              new TerminalWidget(app, nullptr, baseConfig, ownConfig)))) {}

TerminalTab::TerminalTab(GhosttyApp* app, QWidget* parent, QWidget* content)
    : QWidget(parent),
      m_app(app),
      m_layout(new QVBoxLayout(this)),
      m_placeTimer(new QTimer(this)) {
  m_placeTimer->setSingleShot(true);
  connect(m_placeTimer, &QTimer::timeout, this, &TerminalTab::updatePlace);
  connect(app->tabColorRules(), &qhostty::TabColorRules::changed, this,
          &TerminalTab::updatePlace);
  connect(app, &GhosttyApp::tabTitleFormatChanged, this,
          &TerminalTab::updatePlace);
  connect(app, &GhosttyApp::splitHeadersChanged, this,
          &TerminalTab::updateSplitState);
  m_layout->setContentsMargins(0, 0, 0, 0);
  m_layout->setSpacing(0);

  m_layout->addWidget(content);
  const QList<TerminalWidget*> all = terminals();
  applyConfig(all.constFirst()->config());
  for (TerminalWidget* terminal : all) {
    connectTerminal(terminal);
  }
  setActive(all.constFirst());
}

TerminalTab* TerminalTab::moveToNewTab(GhosttyApp* app,
                                       TerminalWidget* terminal,
                                       QWidget* parent) {
  TerminalTab* source = tabOf(terminal);
  if (source == nullptr || source->terminals().size() < 2) {
    return nullptr;
  }
  source->releaseTerminal(terminal);
  return fromTerminal(app, terminal, parent);
}

TerminalTab* TerminalTab::fromTerminal(GhosttyApp* app,
                                       TerminalWidget* terminal,
                                       QWidget* parent) {
  return new TerminalTab(app, parent,
                         static_cast<QWidget*>(new SplitPane(terminal)));
}

namespace {

const QString directoryKey = QStringLiteral("directory");
// What the terminal starts, and what the shell then runs.
const QString startKey = QStringLiteral("start");
const QString commandKey = QStringLiteral("command");
const QString childrenKey = QStringLiteral("children");
const QString verticalKey = QStringLiteral("vertical");
const QString sizesKey = QStringLiteral("sizes");
const QString contentKey = QStringLiteral("content");
const QString activeKey = QStringLiteral("active");
const QString titleKey = QStringLiteral("title");
const QString colorKey = QStringLiteral("color");

QSplitter* newSplitter(Qt::Orientation orientation) {
  auto* splitter = new QSplitter(orientation);
  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(1);
  return splitter;
}

void collectTerminals(QWidget* widget, QList<TerminalWidget*>& terminals) {
  if (const auto* pane = qobject_cast<SplitPane*>(widget)) {
    terminals.append(pane->terminal());
  } else if (auto* splitter = qobject_cast<QSplitter*>(widget)) {
    for (int index = 0; index < splitter->count(); ++index) {
      collectTerminals(splitter->widget(index), terminals);
    }
  }
}

QJsonObject saveContent(const QWidget* widget,
                        const TerminalWidget* active,
                        TerminalTab::Commands commands) {
  if (const auto* pane = qobject_cast<const SplitPane*>(widget)) {
    const TerminalWidget* terminal = pane->terminal();
    QJsonObject state = {{directoryKey, terminal->currentDirectory()},
                         {activeKey, terminal == active}};
    if (commands == TerminalTab::Commands::Save) {
      state.insert(startKey, terminal->startCommand());
      state.insert(commandKey, qhostty::runningCommand(terminal->surface()));
    }
    return state;
  }
  const auto* splitter = qobject_cast<const QSplitter*>(widget);
  if (splitter == nullptr) {
    return {};
  }
  QJsonArray children;
  QJsonArray sizes;
  for (int index = 0; index < splitter->count(); ++index) {
    children.append(saveContent(splitter->widget(index), active, commands));
    sizes.append(splitter->sizes().at(index));
  }
  return {{verticalKey, splitter->orientation() == Qt::Vertical},
          {childrenKey, children},
          {sizesKey, sizes}};
}

QWidget* restoreContent(GhosttyApp* app,
                        const QJsonObject& state,
                        TerminalWidget*& active,
                        const qhostty::OwnConfigPointer& ownConfig) {
  const QJsonArray children = state.value(childrenKey).toArray();
  if (children.size() == 1) {
    return restoreContent(app, children.first().toObject(), active, ownConfig);
  }
  if (children.isEmpty()) {
    const QString directory = state.value(directoryKey).toString();
    const QByteArray path = directory.toUtf8();
    ghostty_surface_config_s config = ghostty_surface_config_new();
    config.context = GHOSTTY_SURFACE_CONTEXT_TAB;
    // The folder can be gone.
    if (!directory.isEmpty() && QFileInfo(directory).isDir()) {
      config.working_directory = path.constData();
    }
    const QByteArray start = state.value(startKey).toString().toUtf8();
    if (!start.isEmpty()) {
      config.command = start.constData();
    }
    // As input, so that the shell stays after the command.
    const QByteArray input = state.value(commandKey).toString().toUtf8() + '\n';
    if (start.isEmpty() && input.size() > 1) {
      config.initial_input = input.constData();
    }
    auto* terminal = new TerminalWidget(app, nullptr, &config, ownConfig);
    if (active == nullptr || state.value(activeKey).toBool()) {
      active = terminal;
    }
    return new SplitPane(terminal);
  }

  QSplitter* splitter = newSplitter(
      state.value(verticalKey).toBool() ? Qt::Vertical : Qt::Horizontal);
  QList<int> sizes;
  const QJsonArray savedSizes = state.value(sizesKey).toArray();
  for (qsizetype index = 0; index < children.size(); ++index) {
    splitter->addWidget(
        restoreContent(app, children.at(index).toObject(), active, ownConfig));
    sizes.append(savedSizes.at(index).toInt());
  }
  // A zoomed split hides the others, which then have no size.
  if (sizes.contains(0)) {
    sizes.fill(1);
  }
  splitter->setSizes(sizes);
  return splitter;
}

}  // namespace

QJsonObject TerminalTab::saveState() const {
  return saveLayout(Commands::Omit);
}

QStringList TerminalTab::layoutCommands() const {
  QStringList commands;
  for (const TerminalWidget* terminal : terminals()) {
    const QString command = terminal->startCommand().isEmpty()
                                ? qhostty::runningCommand(terminal->surface())
                                : terminal->startCommand();
    if (!command.isEmpty()) {
      commands.append(command);
    }
  }
  return commands;
}

QJsonObject TerminalTab::saveLayout(Commands commands) const {
  return {{contentKey,
           saveContent(m_layout->itemAt(0)->widget(), m_active, commands)},
          {titleKey, m_titleOverride},
          {colorKey, qhostty::tabColorId(m_colorRole)}};
}

TerminalTab* TerminalTab::restore(GhosttyApp* app,
                                  QWidget* parent,
                                  const QJsonObject& state,
                                  const qhostty::OwnConfigPointer& ownConfig) {
  TerminalWidget* active = nullptr;
  auto* tab =
      new TerminalTab(app, parent,
                      restoreContent(app, state.value(contentKey).toObject(),
                                     active, ownConfig));
  tab->setActive(active);
  tab->m_titleOverride = state.value(titleKey).toString();
  tab->m_colorRole =
      qhostty::tabColorRoleFromId(state.value(colorKey).toString());
  return tab;
}

QList<TerminalWidget*> TerminalTab::terminals() const {
  QList<TerminalWidget*> result;
  // The layout is empty after the last terminal moved to another tab.
  if (const QLayoutItem* content = m_layout->itemAt(0)) {
    collectTerminals(content->widget(), result);
  }
  return result;
}

QString TerminalTab::title() const {
  QString result = tr("Terminal");
  if (!m_titleOverride.isEmpty()) {
    result = m_titleOverride;
  } else if (!m_formattedTitle.isEmpty()) {
    result = m_formattedTitle;
  } else if (m_active != nullptr && !m_active->title().isEmpty()) {
    result = m_active->title();
  } else if (m_active != nullptr && !m_active->workingDirectory().isEmpty()) {
    // A restored tab starts its shell when it becomes visible.
    result = m_active->workingDirectory();
  }

  // The bell-features title feature marks the tab until the terminal that
  // rang is focused or gets input.
  for (const TerminalWidget* terminal : terminals()) {
    if (terminal->bellTitle()) {
      return QStringLiteral("\U0001F514 ") + result;
    }
  }
  return result;
}

void TerminalTab::setTitleOverride(const QString& title) {
  m_titleOverride = title;
  emit titleChanged(this->title());
}

void TerminalTab::setColorRole(qhostty::TabColorRole role) {
  const qhostty::TabColorRole before = colorRole();
  m_colorRole = role;
  if (colorRole() != before) {
    emit colorRoleChanged(colorRole());
  }
}

void TerminalTab::schedulePlaceUpdate() {
  // Do not start again: some programs change the title all the time.
  if (!m_placeTimer->isActive() ||
      m_placeTimer->remainingTimeAsDuration() > placeDelay) {
    m_placeTimer->start(placeDelay);
  }
}

void TerminalTab::updatePlace() {
  const qhostty::TabColorRole before = colorRole();
  const qhostty::TabColorRules& rules = *m_app->tabColorRules();
  const qhostty::TabTitleFormat& format = m_app->tabTitleFormat();
  m_ruleColorRole = qhostty::TabColorRole::None;
  QString formatted;
  if (m_active != nullptr && (!rules.rules().isEmpty() || !format.isEmpty())) {
    qhostty::TabPlace place = qhostty::foregroundPlace(m_active->surface());
    place.directory = m_active->currentDirectory();
    m_ruleColorRole = rules.colorFor(place);
    formatted = format.format(place, m_active->title());
    m_placeTimer->start(placeInterval);
  }
  if (colorRole() != before) {
    emit colorRoleChanged(colorRole());
  }
  if (m_formattedTitle != formatted) {
    m_formattedTitle = formatted;
    emit titleChanged(title());
  }
}

void TerminalTab::setInputScope(InputScope scope) {
  m_inputScope = scope;
  for (TerminalWidget* terminal : terminals()) {
    terminal->setInputScope(scope);
  }
}

QList<TerminalWidget*> TerminalTab::inputPeers(
    const TerminalWidget* terminal) const {
  QList<TerminalWidget*> peers;
  const MainWindow* window = MainWindow::ownerOf(this);
  if (m_inputScope == InputScope::Window && window != nullptr) {
    for (const TerminalTab* tab : window->tabs()) {
      if (tab->m_inputScope == InputScope::Window) {
        peers += tab->terminals();
      }
    }
  } else if (m_inputScope == InputScope::Tab) {
    peers = terminals();
  }
  peers.removeIf(
      [terminal](const TerminalWidget* peer) { return peer == terminal; });
  return peers;
}

void TerminalTab::showEvent(QShowEvent* event) {
  setBackground(false);
  QWidget::showEvent(event);
}

void TerminalTab::hideEvent(QHideEvent* event) {
  setBackground(isHidden());
  QWidget::hideEvent(event);
}

void TerminalTab::setBackground(bool background) {
  for (TerminalWidget* terminal : terminals()) {
    terminal->outputMonitor()->setBackground(background);
  }
}

void TerminalTab::setOutputAlert(bool alert) {
  if (m_outputAlert != alert) {
    m_outputAlert = alert;
    emit outputAlertChanged(alert);
  }
}

bool TerminalTab::present(TerminalWidget* terminal) {
  if (terminal == nullptr || !terminals().contains(terminal)) {
    return false;
  }
  setActive(terminal);
  terminal->setFocus(Qt::OtherFocusReason);
  return true;
}

TerminalWidget* TerminalTab::newSplit(
    TerminalWidget* source,
    ghostty_action_split_direction_e direction,
    const ghostty_surface_config_s* start,
    qhostty::OwnConfigPointer ownConfig) {
  if (source == nullptr) {
    source = m_active;
  }
  if (source == nullptr) {
    return nullptr;
  }

  ghostty_surface_config_s inherited =
      source->inheritedConfig(GHOSTTY_SURFACE_CONTEXT_SPLIT);
  ghostty_surface_config_s config = inherited;
  if (start != nullptr) {
    if (start->working_directory != nullptr) {
      config.working_directory = start->working_directory;
    }
    if (start->font_size > 0) {
      config.font_size = start->font_size;
    }
    config.command = start->command;
    config.initial_input = start->initial_input;
    config.wait_after_command = start->wait_after_command;
  }
  auto* terminal = new TerminalWidget(
      m_app, nullptr, &config,
      ownConfig != nullptr ? std::move(ownConfig) : source->ownConfig());
  source->freeInheritedConfig(inherited);
  connectTerminal(terminal);
  placeTerminal(terminal, source, direction);

  setActive(terminal);
  terminal->setFocus(Qt::ShortcutFocusReason);
  return terminal;
}

void TerminalTab::placeTerminal(TerminalWidget* terminal,
                                TerminalWidget* target,
                                ghostty_action_split_direction_e direction) {
  const bool horizontal = direction == GHOSTTY_SPLIT_DIRECTION_LEFT ||
                          direction == GHOSTTY_SPLIT_DIRECTION_RIGHT;
  const bool before = direction == GHOSTTY_SPLIT_DIRECTION_LEFT ||
                      direction == GHOSTTY_SPLIT_DIRECTION_UP;
  const Qt::Orientation orientation =
      horizontal ? Qt::Horizontal : Qt::Vertical;
  // A new split changes the layout, which ends the zoom as in Ghostty. Hidden
  // splits have no size, so show them first.
  endZoom();
  SplitPane* targetPane = SplitPane::of(target);
  auto* pane = new SplitPane(terminal);
  // The new terminal gets half of the space of the target terminal.
  const int available = horizontal ? targetPane->width() : targetPane->height();

  if (auto* parentSplitter =
          qobject_cast<QSplitter*>(targetPane->parentWidget());
      parentSplitter != nullptr &&
      parentSplitter->orientation() == orientation) {
    const int targetIndex = parentSplitter->indexOf(targetPane);
    const int terminalIndex = before ? targetIndex : targetIndex + 1;
    QList<int> sizes = parentSplitter->sizes();
    parentSplitter->insertWidget(terminalIndex, pane);
    sizes.insert(terminalIndex, available / 2);
    sizes[before ? targetIndex + 1 : targetIndex] = available - available / 2;
    parentSplitter->setSizes(sizes);
  } else {
    QSplitter* splitter = newSplitter(orientation);
    replaceContent(targetPane, splitter);
    if (before) {
      splitter->addWidget(pane);
      splitter->addWidget(targetPane);
    } else {
      splitter->addWidget(targetPane);
      splitter->addWidget(pane);
    }
    splitter->setSizes({available / 2, available - available / 2});
  }

  updateZoomVisibility();
  updateSplitState();
}

void TerminalTab::closeTerminal(TerminalWidget* terminal) {
  if (terminals().size() <= 1) {
    emit closeRequested(this);
    return;
  }

  const bool wasActive = terminal == m_active;
  // Closing a split ends the zoom, and hidden splits have no size.
  endZoom();
  const SplitPlace place = placeOf(terminal);
  releaseTerminal(terminal);
  if (!m_app->closedItems()->keep(ClosedSplit{terminal, place})) {
    terminal->deleteLater();
  }
  if (wasActive && m_active != nullptr) {
    m_active->setFocus(Qt::OtherFocusReason);
  }
}

SplitPlace TerminalTab::placeOf(TerminalWidget* terminal) {
  SplitPlace place;
  place.tab = this;
  SplitPane* pane = SplitPane::of(terminal);
  const auto* splitter = qobject_cast<QSplitter*>(pane->parentWidget());
  if (splitter != nullptr && splitter->count() > 1) {
    const int index = splitter->indexOf(pane);
    place.beforeNeighbor = index == 0;
    place.neighbor = splitter->widget(place.beforeNeighbor ? 1 : index - 1);
    place.orientation = splitter->orientation();
    place.sizes = splitter->sizes();
  }
  return place;
}

void TerminalTab::reopenTerminal(TerminalWidget* terminal,
                                 const SplitPlace& place) {
  connectTerminal(terminal);
  if (place.neighbor == nullptr || tabOf(place.neighbor) != this) {
    // The layout changed.
    placeTerminal(terminal, m_active, GHOSTTY_SPLIT_DIRECTION_RIGHT);
    return;
  }
  endZoom();
  auto* splitter = qobject_cast<QSplitter*>(place.neighbor->parentWidget());
  if (splitter == nullptr || splitter->orientation() != place.orientation) {
    splitter = newSplitter(place.orientation);
    replaceContent(place.neighbor, splitter);
    splitter->addWidget(place.neighbor);
    place.neighbor->show();
  }
  const int neighborIndex = splitter->indexOf(place.neighbor);
  splitter->insertWidget(
      place.beforeNeighbor ? neighborIndex : neighborIndex + 1,
      new SplitPane(terminal));
  if (splitter->count() == place.sizes.size()) {
    splitter->setSizes(place.sizes);
  }
  updateZoomVisibility();
  updateSplitState();
}

std::optional<bool> TerminalTab::handleAction(TerminalWidget* source,
                                              const ghostty_action_s& action) {
  switch (action.tag) {
    case GHOSTTY_ACTION_NEW_SPLIT:
      return newSplit(source, action.action.new_split) != nullptr;
    case GHOSTTY_ACTION_GOTO_SPLIT:
      return focusSplit(action.action.goto_split);
    case GHOSTTY_ACTION_RESIZE_SPLIT:
      return resizeSplit(action.action.resize_split);
    case GHOSTTY_ACTION_EQUALIZE_SPLITS:
      equalizeSplits();
      return true;
    case GHOSTTY_ACTION_TOGGLE_SPLIT_ZOOM:
      // The buttons of a header also work in a window without the focus.
      if (terminals().contains(source)) {
        setActive(source);
      }
      toggleZoom();
      return true;
    default:
      return std::nullopt;
  }
}

int TerminalTab::targetIndex(int value, int current, int count) {
  if (count == 0) {
    return -1;
  }
  switch (value) {
    case GHOSTTY_GOTO_TAB_PREVIOUS:
      return (current - 1 + count) % count;
    case GHOSTTY_GOTO_TAB_NEXT:
      return (current + 1) % count;
    case GHOSTTY_GOTO_TAB_LAST:
      return count - 1;
    default:
      return value <= 0 ? -1 : (std::min)(value, count) - 1;
  }
}

int TerminalTab::movedIndex(int index, int amount, int count) {
  const int moved = (index + amount) % count;
  return moved < 0 ? moved + count : moved;
}

TerminalTab* TerminalTab::tabOf(const QWidget* widget) {
  for (QWidget* parent = widget != nullptr ? widget->parentWidget() : nullptr;
       parent != nullptr; parent = parent->parentWidget()) {
    if (auto* tab = qobject_cast<TerminalTab*>(parent)) {
      return tab;
    }
  }
  return nullptr;
}

bool TerminalTab::moveTerminal(TerminalWidget* terminal,
                               TerminalWidget* target,
                               ghostty_action_split_direction_e direction) {
  TerminalTab* source = tabOf(terminal);
  if (source == nullptr || terminal == target || tabOf(target) != this ||
      (source == this && terminals().size() < 2)) {
    return false;
  }

  source->releaseTerminal(terminal);
  placeTerminal(terminal, target, direction);
  connectTerminal(terminal);
  setActive(terminal);
  terminal->setFocus(Qt::OtherFocusReason);
  return true;
}

void TerminalTab::releaseTerminal(TerminalWidget* terminal) {
  disconnect(terminal, nullptr, this, nullptr);
  SplitPane* pane = SplitPane::of(terminal);
  auto* splitter = qobject_cast<QSplitter*>(pane->parentWidget());
  pane->release();
  if (splitter != nullptr) {
    collapseSplitter(splitter);
  }

  m_zoomed = false;
  if (m_active == terminal) {
    const QList<TerminalWidget*> remaining = terminals();
    setActive(remaining.isEmpty() ? nullptr : remaining.constFirst());
  }
  updateZoomVisibility();
  updateSplitState();
}

void TerminalTab::startDrag(TerminalWidget* terminal) {
  auto* mime = new QMimeData();
  qhostty::setDragPointer(*mime, qhostty::surfaceMimeType, terminal);
  // The tab can close during the drag, so it cannot own the drag.
  auto* drag = new QDrag(m_app);
  drag->setMimeData(mime);
  const QPixmap preview = terminal->grab();
  if (!preview.isNull()) {
    drag->setPixmap(
        preview.scaledToWidth((std::min)(preview.width(), maximumPreviewWidth),
                              Qt::SmoothTransformation));
  }

  const QPointer<TerminalTab> self = this;
  drag->exec(Qt::MoveAction);
  if (self == nullptr) {
    return;
  }
  // The drop target took the last terminal. The window removes this tab
  // after the drag, because the drag still uses it.
  if (terminals().isEmpty()) {
    emit emptied(this);
  }
}

bool TerminalTab::focusSplit(ghostty_action_goto_split_e direction) {
  const QList<TerminalWidget*> all = terminals();
  if (m_active == nullptr || all.size() < 2) {
    return false;
  }

  const qsizetype currentIndex = all.indexOf(m_active);
  if (direction == GHOSTTY_GOTO_SPLIT_PREVIOUS ||
      direction == GHOSTTY_GOTO_SPLIT_NEXT) {
    const qsizetype delta = direction == GHOSTTY_GOTO_SPLIT_PREVIOUS ? -1 : 1;
    const qsizetype index = (currentIndex + delta + all.size()) % all.size();
    keepZoomForNavigation();
    setActive(all.at(index));
    m_active->setFocus(Qt::ShortcutFocusReason);
    return true;
  }

  QList<QPoint> centers;
  centers.reserve(all.size());
  for (TerminalWidget* terminal : all) {
    centers.append(terminal->mapTo(this, terminal->rect().center()));
  }
  const int next = qhostty::directionalNeighbor(
      centers, static_cast<int>(currentIndex), direction);
  if (next < 0) {
    return false;
  }
  keepZoomForNavigation();
  setActive(all.at(next));
  m_active->setFocus(Qt::ShortcutFocusReason);
  return true;
}

void TerminalTab::keepZoomForNavigation() {
  // Navigation ends the zoom, unless split-preserve-zoom has navigation:
  // then the zoom moves to the new split.
  constexpr unsigned navigation = 1U << 0U;
  const auto preserve =
      qhostty::configValue<unsigned>(m_active->config(), "split-preserve-zoom");
  if ((preserve.value_or(0) & navigation) == 0) {
    m_zoomed = false;
  }
}

bool TerminalTab::resizeSplit(const ghostty_action_resize_split_s& resize) {
  if (m_active == nullptr || resize.amount == 0) {
    return false;
  }

  const bool horizontal = resize.direction == GHOSTTY_RESIZE_SPLIT_LEFT ||
                          resize.direction == GHOSTTY_RESIZE_SPLIT_RIGHT;
  const Qt::Orientation orientation =
      horizontal ? Qt::Horizontal : Qt::Vertical;

  QWidget* child = SplitPane::of(m_active);
  auto* splitter = qobject_cast<QSplitter*>(child->parentWidget());
  while (splitter != nullptr && splitter->orientation() != orientation) {
    child = splitter;
    splitter = qobject_cast<QSplitter*>(splitter->parentWidget());
  }
  if (splitter == nullptr) {
    return false;
  }

  QList<int> sizes = splitter->sizes();
  const int index = splitter->indexOf(child);
  if (!qhostty::resizeAdjacent(sizes, index, resize.direction, resize.amount)) {
    return false;
  }
  splitter->setSizes(sizes);
  return true;
}

void TerminalTab::equalizeSplits() {
  for (QSplitter* splitter :
       findChildren<QSplitter*>(Qt::FindChildrenRecursively)) {
    splitter->setSizes(QList<int>(splitter->count(), 1));
  }
}

void TerminalTab::toggleZoom() {
  if (m_active == nullptr) {
    return;
  }

  m_zoomed = !m_zoomed;
  updateZoomVisibility();
}

void TerminalTab::endZoom() {
  if (!m_zoomed) {
    return;
  }
  m_zoomed = false;
  updateZoomVisibility();
  // Gives the shown splits their sizes now, not with the next event.
  for (QSplitter* splitter : findChildren<QSplitter*>()) {
    splitter->refresh();
  }
}

bool TerminalTab::hasRunningProcess() const {
  const QList<TerminalWidget*> all = terminals();
  return std::any_of(
      all.cbegin(), all.cend(), [](const TerminalWidget* terminal) {
        return terminal->surface() != nullptr &&
               ghostty_surface_needs_confirm_quit(terminal->surface());
      });
}

QStringList TerminalTab::runningPrograms() const {
  QStringList programs;
  for (const TerminalWidget* terminal : terminals()) {
    programs += terminal->runningPrograms();
  }
  return programs;
}

bool TerminalTab::canClose() {
  return !hasRunningProcess() ||
         m_app->confirmClose(
             this, tr("Close tab?"),
             tr("One or more processes are still running in this tab."),
             runningPrograms());
}

void TerminalTab::connectTerminal(TerminalWidget* terminal) {
  terminal->setInputScope(m_inputScope);
  connect(terminal, &TerminalWidget::focused, this,
          [this, terminal] { setActive(terminal); });
  connect(terminal, &TerminalWidget::titleChanged, this,
          [this, terminal](const QString&) {
            if (terminal == m_active) {
              schedulePlaceUpdate();
            }
            if (terminal == m_active && m_titleOverride.isEmpty()) {
              emit titleChanged(title());
            }
          });
  connect(terminal, &TerminalWidget::bellChanged, this,
          [this] { emit titleChanged(title()); });
  connect(terminal, &TerminalWidget::outputAlerted, this, [this] {
    // Only a background tab. The others also stay as they are while the window
    // is hidden.
    if (isHidden()) {
      setOutputAlert(true);
    }
  });
  connect(terminal, &TerminalWidget::tabTitleChanged, this,
          [this](const QString& title) { setTitleOverride(title); });
  connect(terminal, &TerminalWidget::closeRequested, this,
          [this](TerminalWidget* closed) { closeTerminal(closed); });
  connect(terminal, &TerminalWidget::configChanged, this,
          &TerminalTab::configChanged);
  connect(terminal, &TerminalWidget::newTabRequested, this,
          [this, terminal] { emit newTabRequested(terminal); });
  connect(terminal, &TerminalWidget::newWindowRequested, this,
          [this, terminal] { emit newWindowRequested(terminal); });
  connect(terminal, &TerminalWidget::workingDirectoryChanged, this,
          [this, terminal](const QString& directory) {
            if (terminal == m_active) {
              emit workingDirectoryChanged(directory);
            }
          });
  connect(terminal, &TerminalWidget::dragRequested, this,
          [this, terminal] { startDrag(terminal); });
}

void TerminalTab::setActive(TerminalWidget* terminal) {
  if (m_active == terminal) {
    return;
  }
  m_active = terminal;
  setFocusProxy(terminal);
  schedulePlaceUpdate();
  updateZoomVisibility();
  updateSplitState();
  emit titleChanged(title());
}

void TerminalTab::updateSplitState() {
  // unfocused-split-opacity dims every split except the active one.
  const QList<TerminalWidget*> all = terminals();
  for (TerminalWidget* terminal : all) {
    terminal->setSplitDimmed(all.size() > 1 && terminal != m_active);
    terminal->setSplitCount(static_cast<int>(all.size()));
    SplitPane* pane = SplitPane::of(terminal);
    pane->setHeaderVisible(all.size() > 1 && m_app->splitHeaders());
    pane->header()->setActive(terminal == m_active);
  }
}

void TerminalTab::applyConfig(ghostty_config_t config) {
  if (const std::optional<QColor> color =
          qhostty::configColor(config, "split-divider-color")) {
    setStyleSheet(QStringLiteral("QSplitter::handle { background: %1; }")
                      .arg(color->name()));
  } else {
    setStyleSheet(QString());
  }
}

void TerminalTab::collapseSplitter(QSplitter* splitter) {
  if (splitter == nullptr || splitter->count() != 1) {
    return;
  }

  QWidget* remaining = splitter->widget(0);
  remaining->setParent(nullptr);
  replaceContent(splitter, remaining);
  splitter->deleteLater();
}

void TerminalTab::replaceContent(QWidget* current, QWidget* replacement) {
  if (auto* splitter = qobject_cast<QSplitter*>(current->parentWidget())) {
    splitter->replaceWidget(splitter->indexOf(current), replacement);
  } else {
    // The caller owns the old item.
    const std::unique_ptr<QLayoutItem> item(
        m_layout->replaceWidget(current, replacement));
  }
}

void TerminalTab::updateZoomVisibility() {
  for (TerminalWidget* terminal : terminals()) {
    SplitPane* pane = SplitPane::of(terminal);
    pane->setVisible(!m_zoomed || terminal == m_active);
    pane->header()->setZoomed(m_zoomed);
  }
}
