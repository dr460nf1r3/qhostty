#include "ClosedItems.h"

#include "ConfigReader.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QScopedValueRollback>
#include <QTimer>

#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

namespace {

bool hasEnded(const TerminalWidget* terminal) {
  return terminal->surface() != nullptr &&
         ghostty_surface_process_exited(terminal->surface());
}

bool hasEnded(const TerminalTab* tab) {
  const QList<TerminalWidget*> terminals = tab->terminals();
  return std::all_of(
      terminals.cbegin(), terminals.cend(),
      [](const TerminalWidget* terminal) { return hasEnded(terminal); });
}

// The terminals and tabs that the item keeps alive.
QList<QWidget*> widgetsOf(const ClosedSplit& split) {
  return {split.terminal.data()};
}

QList<QWidget*> widgetsOf(const ClosedTab& tab) {
  return {tab.tab.data()};
}

QList<QWidget*> widgetsOf(const ClosedWindow& window) {
  QList<QWidget*> result;
  for (const ClosedTab& tab : window.tabs) {
    result.append(tab.tab.data());
  }
  return result;
}

template <typename Item>
QList<QWidget*> liveWidgets(const Item& item) {
  QList<QWidget*> result =
      std::visit([](const auto& value) { return widgetsOf(value); }, item);
  result.removeAll(nullptr);
  return result;
}

void present(TerminalWidget* terminal) {
  auto* window = terminal == nullptr
                     ? nullptr
                     : qobject_cast<MainWindow*>(terminal->window());
  if (window != nullptr) {
    ghostty_action_s action = {};
    action.tag = GHOSTTY_ACTION_PRESENT_TERMINAL;
    std::ignore = window->handleAction(terminal, action);
  }
}

}  // namespace

ClosedItems::ClosedItems(GhosttyApp* app) : QObject(app), m_app(app) {}

ClosedItems::~ClosedItems() {
  for (const Closed& closed : std::as_const(m_closed)) {
    qDeleteAll(liveWidgets(closed.item));
  }
}

bool ClosedItems::keep(const ClosedSplit& split) {
  if (hasEnded(split.terminal) || !add(split)) {
    return false;
  }
  connect(split.terminal, &TerminalWidget::closeRequested, this,
          &ClosedItems::forget);
  return true;
}

bool ClosedItems::keep(const ClosedTab& tab) {
  if (hasEnded(tab.tab) || !add(tab)) {
    return false;
  }
  connect(tab.tab, &TerminalTab::closeRequested, this, &ClosedItems::forget);
  return true;
}

bool ClosedItems::keep(const ClosedWindow& window) {
  const bool ended =
      std::all_of(window.tabs.cbegin(), window.tabs.cend(),
                  [](const ClosedTab& closed) { return hasEnded(closed.tab); });
  if (ended || !add(window)) {
    return false;
  }
  for (const ClosedTab& closed : window.tabs) {
    connect(closed.tab, &TerminalTab::closeRequested, this,
            &ClosedItems::forget);
  }
  return true;
}

std::optional<std::chrono::milliseconds> ClosedItems::timeout() const {
  using std::chrono::milliseconds;
  using std::chrono::nanoseconds;
  const quint64 value =
      qhostty::configValue<uint64_t>(m_app->config(), "undo-timeout")
          .value_or(0);
  if (m_stopped || value == 0 || m_app->isEmbedded()) {
    return std::nullopt;
  }
  // The limit of a timer is about 24 days.
  constexpr milliseconds longest((std::numeric_limits<int>::max)());
  constexpr quint64 longestValue = nanoseconds(longest).count();
  return std::chrono::ceil<milliseconds>(
      nanoseconds((std::min)(value, longestValue)));
}

bool ClosedItems::add(std::variant<ClosedSplit, ClosedTab, ClosedWindow> item) {
  const std::optional<std::chrono::milliseconds> duration = timeout();
  if (!duration.has_value()) {
    return false;
  }
  const quint64 id = ++m_lastId;
  m_closed.append({id, std::move(item)});
  if (!m_redoing) {
    m_reopened.clear();
  }
  QTimer::singleShot(*duration, this, [this, id] { expire(id); });
  return true;
}

void ClosedItems::addReopened(decltype(Reopened::item) item) {
  const std::optional<std::chrono::milliseconds> duration = timeout();
  if (!duration.has_value()) {
    return;
  }
  const quint64 id = ++m_lastId;
  m_reopened.append({id, std::move(item)});
  QTimer::singleShot(*duration, this, [this, id] {
    m_reopened.removeIf([id](const Reopened& entry) { return entry.id == id; });
  });
}

void ClosedItems::forget(const QWidget* widget) {
  for (const Closed& closed : std::as_const(m_closed)) {
    for (QWidget* kept : liveWidgets(closed.item)) {
      if (kept == widget) {
        disconnect(kept, nullptr, this, nullptr);
        kept->deleteLater();
      }
    }
  }
  m_closed.removeIf([widget](const Closed& closed) {
    const QList<QWidget*> kept = liveWidgets(closed.item);
    return std::all_of(
        kept.cbegin(), kept.cend(),
        [widget](const QWidget* other) { return other == widget; });
  });
}

void ClosedItems::expire(quint64 id) {
  const auto found =
      std::find_if(m_closed.begin(), m_closed.end(),
                   [id](const Closed& closed) { return closed.id == id; });
  if (found == m_closed.end()) {
    return;
  }
  const QList<QWidget*> widgets = liveWidgets(found->item);
  m_closed.erase(found);
  for (QWidget* widget : widgets) {
    disconnect(widget, nullptr, this, nullptr);
    widget->deleteLater();
  }
}

void ClosedItems::clear() {
  while (!m_closed.isEmpty()) {
    expire(m_closed.constLast().id);
  }
  m_reopened.clear();
}

void ClosedItems::stop() {
  m_stopped = true;
  clear();
}

bool ClosedItems::undo() {
  if (m_closed.isEmpty()) {
    return false;
  }
  const Closed closed = m_closed.takeLast();
  for (QWidget* widget : liveWidgets(closed.item)) {
    disconnect(widget, nullptr, this, nullptr);
  }
  std::visit([this](const auto& item) { reopen(item); }, closed.item);
  return true;
}

bool ClosedItems::redo() {
  const QScopedValueRollback<bool> redoing(m_redoing, true);
  while (!m_reopened.isEmpty()) {
    const Reopened reopened = m_reopened.takeLast();
    if (const auto* window =
            std::get_if<QPointer<MainWindow>>(&reopened.item)) {
      if (*window != nullptr) {
        (*window)->closeConfirmed();
        return true;
      }
    } else if (const auto* tab =
                   std::get_if<QPointer<TerminalTab>>(&reopened.item)) {
      if (MainWindow* owner = MainWindow::ownerOf(*tab)) {
        owner->removeTab(*tab);
        return true;
      }
    } else if (const auto* terminal =
                   std::get_if<QPointer<TerminalWidget>>(&reopened.item)) {
      if (TerminalTab* owner = TerminalTab::tabOf(*terminal)) {
        owner->closeTerminal(*terminal);
        return true;
      }
    }
  }
  return false;
}

void ClosedItems::reopen(const ClosedSplit& split) {
  if (split.place.tab != nullptr) {
    split.place.tab->reopenTerminal(split.terminal, split.place);
  } else {
    // The rest of the tab is gone.
    MainWindow* window = m_app->windowForNewTab();
    if (window == nullptr) {
      window = new MainWindow(m_app, nullptr, nullptr, false);
    }
    TerminalTab* tab = TerminalTab::fromTerminal(m_app, split.terminal, window);
    window->adoptTab(tab, tab->title());
    window->show();
  }
  present(split.terminal);
  addReopened(split.terminal);
}

void ClosedItems::reopen(const ClosedTab& tab) {
  MainWindow* window = tab.window;
  if (window == nullptr) {
    window = new MainWindow(m_app, nullptr, nullptr, false);
  }
  window->adoptTab(tab.tab, tab.title, tab.index);
  window->show();
  present(tab.tab->activeTerminal());
  addReopened(tab.tab);
}

void ClosedItems::reopen(const ClosedWindow& closed) {
  auto* window = new MainWindow(m_app, nullptr, nullptr, false);
  window->restoreGeometry(closed.geometry);
  TerminalTab* current = nullptr;
  for (const ClosedTab& tab : closed.tabs) {
    if (tab.tab == nullptr) {
      continue;
    }
    window->adoptTab(tab.tab, tab.title, tab.index);
    if (current == nullptr || tab.index == closed.currentIndex) {
      current = tab.tab;
    }
  }
  window->show();
  if (current != nullptr) {
    present(current->activeTerminal());
  }
  addReopened(window);
}
