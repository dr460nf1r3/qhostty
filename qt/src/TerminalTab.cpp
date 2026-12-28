#include "TerminalTab.h"

#include "ClosedItems.h"
#include "ConfigReader.h"
#include "DragMime.h"
#include "GhosttyApp.h"
#include "OutputMonitor.h"
#include "SplitPane.h"
#include "TabColorRules.h"
#include "TabSet.h"
#include "TerminalProcess.h"
#include "TerminalWidget.h"

#include <QDrag>
#include <QFileInfo>
#include <QMimeData>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;

namespace {
constexpr int maximumPreviewWidth = 240;
// The shell sets the title just before it starts a program.
constexpr auto placeDelay = 300ms;
// Programs such as ssh and sudo can start and end without a new title.
constexpr auto placeInterval = 2s;
// A new program can start others first, for example a shell before podman.
constexpr int placeChecks = 3;

using Direction = SplitTree::Direction;

Direction directionOf(ghostty_action_split_direction_e direction) {
  switch (direction) {
    case GHOSTTY_SPLIT_DIRECTION_LEFT:
      return Direction::Left;
    case GHOSTTY_SPLIT_DIRECTION_RIGHT:
      return Direction::Right;
    case GHOSTTY_SPLIT_DIRECTION_UP:
      return Direction::Up;
    default:
      return Direction::Down;
  }
}

Direction directionOf(ghostty_action_resize_split_direction_e direction) {
  switch (direction) {
    case GHOSTTY_RESIZE_SPLIT_LEFT:
      return Direction::Left;
    case GHOSTTY_RESIZE_SPLIT_RIGHT:
      return Direction::Right;
    case GHOSTTY_RESIZE_SPLIT_UP:
      return Direction::Up;
    default:
      return Direction::Down;
  }
}

// Null for the previous and the next split.
std::optional<Direction> directionOf(ghostty_action_goto_split_e direction) {
  switch (direction) {
    case GHOSTTY_GOTO_SPLIT_LEFT:
      return Direction::Left;
    case GHOSTTY_GOTO_SPLIT_RIGHT:
      return Direction::Right;
    case GHOSTTY_GOTO_SPLIT_UP:
      return Direction::Up;
    case GHOSTTY_GOTO_SPLIT_DOWN:
      return Direction::Down;
    default:
      return std::nullopt;
  }
}

// All leaves in the tree of a tab are panes.
TerminalWidget* terminalOf(const QWidget* leaf) {
  return qobject_cast<const SplitPane*>(leaf)->terminal();
}

}  // namespace

TerminalTab::TerminalTab(GhosttyApp* app,
                         QWidget* parent,
                         const qhostty::TerminalStart& start)
    : TerminalTab(app, parent, [&](SplitTree& splits) {
        splits.insertFirst(
            new SplitPane(new TerminalWidget(app, nullptr, start)));
      }) {}

TerminalTab::TerminalTab(GhosttyApp* app,
                         QWidget* parent,
                         const std::function<void(SplitTree&)>& fill)
    : QWidget(parent),
      m_app(app),
      m_splits(this),
      m_placeTimer(new QTimer(this)) {
  m_placeTimer->setSingleShot(true);
  connect(m_placeTimer, &QTimer::timeout, this, &TerminalTab::updatePlace);
  connect(app->tabColorRules(), &qhostty::TabColorRules::changed, this,
          &TerminalTab::updatePlace);
  connect(app, &GhosttyApp::tabTitleFormatChanged, this,
          &TerminalTab::updatePlace);
  connect(app, &GhosttyApp::preferenceChanged, this, [this] {
    updateSplitState();
    updatePlace();
    updateCommandStatus();
  });

  fill(m_splits);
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
  return new TerminalTab(app, parent, [terminal](SplitTree& splits) {
    splits.insertFirst(new SplitPane(terminal));
  });
}

namespace {

const QString directoryKey = QStringLiteral("directory");
// What the terminal starts, and what the shell then runs.
const QString startKey = QStringLiteral("start");
const QString commandKey = QStringLiteral("command");
const QString contentKey = QStringLiteral("content");
const QString activeKey = QStringLiteral("active");
const QString titleKey = QStringLiteral("title");
const QString colorKey = QStringLiteral("color");

qhostty::TerminalStart startFromState(
    const QJsonObject& state,
    const qhostty::OwnConfigPointer& ownConfig) {
  qhostty::TerminalStart start{.context = GHOSTTY_SURFACE_CONTEXT_TAB,
                               .ownConfig = ownConfig};
  // The folder can be gone.
  const QString directory = state.value(directoryKey).toString();
  if (!directory.isEmpty() && QFileInfo(directory).isDir()) {
    start.directory = directory;
  }
  start.command = state.value(startKey).toString();
  // As input, so that the shell stays after the command.
  const QString input = state.value(commandKey).toString();
  if (start.command.isEmpty() && !input.isEmpty()) {
    start.initialInput = input + u'\n';
  }
  return start;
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
  const auto saveTerminal = [this, commands](const QWidget* leaf) {
    const TerminalWidget* terminal = terminalOf(leaf);
    QJsonObject state = {{directoryKey, terminal->currentDirectory()},
                         {activeKey, terminal == m_active}};
    if (commands == Commands::Save) {
      state.insert(startKey, terminal->startCommand());
      state.insert(commandKey, qhostty::runningCommand(terminal->surface()));
    }
    return state;
  };
  return {{contentKey, m_splits.save(saveTerminal)},
          {titleKey, m_titleOverride},
          {colorKey, qhostty::tabColorId(m_colorRole)}};
}

TerminalTab* TerminalTab::restore(GhosttyApp* app,
                                  QWidget* parent,
                                  const QJsonObject& state,
                                  const qhostty::OwnConfigPointer& ownConfig) {
  TerminalWidget* active = nullptr;
  const auto loadTerminal = [&](const QJsonObject& leaf) {
    auto* terminal =
        new TerminalWidget(app, nullptr, startFromState(leaf, ownConfig));
    if (active == nullptr || leaf.value(activeKey).toBool()) {
      active = terminal;
    }
    return new SplitPane(terminal);
  };
  auto* tab = new TerminalTab(app, parent, [&](SplitTree& splits) {
    splits.load(state.value(contentKey).toObject(), loadTerminal);
  });
  tab->setActive(active);
  tab->m_titleOverride = state.value(titleKey).toString();
  tab->m_colorRole =
      qhostty::tabColorRoleFromId(state.value(colorKey).toString());
  return tab;
}

QList<TerminalWidget*> TerminalTab::terminals() const {
  QList<TerminalWidget*> result;
  // Empty after the last terminal moved to another tab.
  for (const QWidget* leaf : m_splits.leaves()) {
    result.append(terminalOf(leaf));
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
    emit markChanged();
  }
}

void TerminalTab::schedulePlaceUpdate() {
  m_placeChecks = placeChecks;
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
  const bool marksContainers =
      m_app->isEnabled(GhosttyApp::Preference::ContainerMarks);
  bool isWatched = !rules.rules().isEmpty() || !format.isEmpty();
  QString formatted;
  for (TerminalWidget* terminal : terminals()) {
    qhostty::TabPlace place;
    if (isWatched || marksContainers) {
      place = qhostty::foregroundPlace(terminal->surface());
    }
    const bool isMarked = marksContainers && place.container;
    terminal->setContainerMark(isMarked ? place.container->displayName()
                                        : QString());
    isWatched = isWatched || isMarked || place.startsContainer;
    if (terminal == m_active) {
      place.directory = terminal->currentDirectory();
      m_ruleColorRole = rules.colorFor(place);
      if (isMarked && m_ruleColorRole == qhostty::TabColorRole::None) {
        m_ruleColorRole = place.container->colorRole();
      }
      formatted = format.format(place, terminal->title());
    }
  }
  // Without rules and a format, only a container is of interest. It is rare, so
  // the timer stops if there is none.
  m_placeChecks = (std::max)(m_placeChecks - 1, 0);
  if (isWatched || (marksContainers && m_placeChecks > 0)) {
    m_placeTimer->start(placeInterval);
  }
  if (colorRole() != before) {
    emit markChanged();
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

TabSet* TerminalTab::tabSet() const {
  return m_tabSet;
}

void TerminalTab::setTabSet(TabSet* tabs) {
  m_tabSet = tabs;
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
    // The user sees or saw it.
    terminal->clearCommandResult();
  }
  updateCommandStatus();
}

void TerminalTab::updateCommandStatus() {
  using qhostty::CommandStatus;
  const bool enabled = m_app->isEnabled(GhosttyApp::Preference::CommandStatus);
  CommandStatus status = CommandStatus::None;
  QString text;
  for (const TerminalWidget* terminal : terminals()) {
    // The user sees the result of a command in the split itself.
    const qhostty::ProgramStatus* program =
        enabled ? terminal->programStatus() : nullptr;
    SplitPane::of(terminal)->header()->setStatus(
        program == nullptr ? CommandStatus::None : program->commandStatus(),
        program == nullptr ? QString() : program->text());
    if (enabled && isHidden() && terminal->commandStatus() > status) {
      status = terminal->commandStatus();
      text = terminal->statusText();
    }
  }
  if (m_commandStatus != status || m_statusText != text) {
    m_commandStatus = status;
    m_statusText = text;
    emit markChanged();
  }
}

void TerminalTab::setOutputAlert(bool alert) {
  if (m_outputAlert != alert) {
    m_outputAlert = alert;
    emit markChanged();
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
    const qhostty::TerminalStart& start) {
  if (source == nullptr) {
    source = m_active;
  }
  if (source == nullptr) {
    return nullptr;
  }

  auto* terminal = new TerminalWidget(
      m_app, nullptr,
      qhostty::TerminalStart::inheriting(source, GHOSTTY_SURFACE_CONTEXT_SPLIT)
          .overriddenBy(start));
  connectTerminal(terminal);
  placeTerminal(terminal, source, direction);

  setActive(terminal);
  terminal->setFocus(Qt::ShortcutFocusReason);
  return terminal;
}

void TerminalTab::placeTerminal(TerminalWidget* terminal,
                                TerminalWidget* target,
                                ghostty_action_split_direction_e direction) {
  m_splits.insert(new SplitPane(terminal), SplitPane::of(target),
                  directionOf(direction));
  updateSplitState();
}

void TerminalTab::closeTerminal(TerminalWidget* terminal) {
  if (terminals().size() <= 1) {
    emit closeRequested(this);
    return;
  }

  const bool wasActive = terminal == m_active;
  // Closing a split ends the zoom, and hidden splits have no size.
  m_splits.setZoomed(nullptr);
  const SplitTree::Place place = releaseTerminal(terminal);
  if (!m_app->closedItems()->keep(ClosedSplit{terminal, this, place})) {
    terminal->deleteLater();
  }
  if (wasActive && m_active != nullptr) {
    m_active->setFocus(Qt::OtherFocusReason);
  }
}

void TerminalTab::reopenTerminal(TerminalWidget* terminal,
                                 const SplitTree::Place& place) {
  connectTerminal(terminal);
  auto* pane = new SplitPane(terminal);
  if (!m_splits.putBack(pane, place)) {
    // The layout changed.
    m_splits.insert(pane, SplitPane::of(m_active), Direction::Right);
  }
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
      m_splits.equalize();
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

SplitTree::Place TerminalTab::releaseTerminal(TerminalWidget* terminal) {
  disconnect(terminal, nullptr, this, nullptr);
  SplitPane* pane = SplitPane::of(terminal);
  // First, because a pane that leaves the tree with the focus in it moves the
  // focus to another split.
  pane->release();
  const SplitTree::Place place = m_splits.take(pane);
  if (m_active == terminal) {
    const QList<TerminalWidget*> remaining = terminals();
    setActive(remaining.isEmpty() ? nullptr : remaining.constFirst());
  }
  updateSplitState();
  return place;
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

  TerminalWidget* next = nullptr;
  if (const std::optional<Direction> side = directionOf(direction)) {
    const QWidget* leaf = m_splits.neighbor(SplitPane::of(m_active), *side);
    if (leaf == nullptr) {
      return false;
    }
    next = terminalOf(leaf);
  } else {
    const qsizetype delta = direction == GHOSTTY_GOTO_SPLIT_PREVIOUS ? -1 : 1;
    next = all.at((all.indexOf(m_active) + delta + all.size()) % all.size());
  }
  keepZoomForNavigation();
  setActive(next);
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
    m_splits.setZoomed(nullptr);
  }
}

bool TerminalTab::resizeSplit(const ghostty_action_resize_split_s& resize) {
  return m_active != nullptr &&
         m_splits.resize(SplitPane::of(m_active), directionOf(resize.direction),
                         resize.amount);
}

void TerminalTab::toggleZoom() {
  if (m_active == nullptr) {
    return;
  }

  m_splits.setZoomed(m_splits.zoomed() == nullptr ? SplitPane::of(m_active)
                                                  : nullptr);
  updateSplitState();
}

void TerminalTab::connectTerminal(TerminalWidget* terminal) {
  terminal->setInputScope(m_inputScope);
  connect(terminal, &TerminalWidget::focused, this,
          [this, terminal] { setActive(terminal); });
  connect(terminal, &TerminalWidget::titleChanged, this,
          [this, terminal](const QString&) {
            schedulePlaceUpdate();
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
  connect(terminal, &TerminalWidget::commandStatusChanged, this,
          &TerminalTab::updateCommandStatus);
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
  if (m_splits.zoomed() != nullptr) {
    m_splits.setZoomed(SplitPane::of(terminal));
  }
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
    pane->setHeaderVisible(
        all.size() > 1 &&
        m_app->isEnabled(GhosttyApp::Preference::SplitHeaders));
    pane->header()->setActive(terminal == m_active);
    pane->header()->setZoomed(m_splits.zoomed() != nullptr);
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
