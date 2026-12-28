#include "TabSet.h"

#include "CloseQuestion.h"
#include "GhosttyApp.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace {

// The tab that a goto_tab action selects, or -1.
int targetIndex(int value, int current, int count) {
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

// The new index for a move_tab action, which wraps around.
int movedIndex(int index, int amount, int count) {
  const int moved = (index + amount) % count;
  return moved < 0 ? moved + count : moved;
}

}  // namespace

TabSet::TabSet(GhosttyApp* app, TabHost* host, QWidget* window)
    : m_app(app), m_host(host), m_window(window) {}

void TabSet::attach(TerminalTab* tab) {
  detach(tab);
  tab->setTabSet(this);
  if (m_inputShared) {
    tab->setInputScope(TerminalTab::InputScope::Window);
  } else if (tab->inputScope() == TerminalTab::InputScope::Window) {
    // The tab comes from another window.
    tab->setInputScope(TerminalTab::InputScope::Terminal);
  }
  connect(tab, &TerminalTab::titleChanged, this,
          [this, tab](const QString& title) {
            const auto index = static_cast<int>(m_host->tabs().indexOf(tab));
            if (index >= 0) {
              m_host->setTabTitle(index, title);
            }
          });
  connect(tab, &TerminalTab::closeRequested, this, &TabSet::remove);
  // The last split moved to another tab.
  connect(tab, &TerminalTab::emptied, this, &TabSet::remove);
  connect(tab, &TerminalTab::newTabRequested, this,
          [this](TerminalWidget* terminal) { m_host->moveToNewTab(terminal); });
}

void TabSet::detach(TerminalTab* tab) {
  disconnect(tab, nullptr, this, nullptr);
  tab->setTabSet(nullptr);
}

TerminalTab* TabSet::tabFor(const TerminalWidget* source) const {
  return source != nullptr ? TerminalTab::tabOf(source)
                           : m_host->tabs().value(m_host->currentTabIndex());
}

std::optional<bool> TabSet::handleAction(TerminalWidget* source,
                                         const ghostty_action_s& action) {
  TerminalTab* tab = tabFor(source);
  if (tab != nullptr) {
    if (const std::optional<bool> result = tab->handleAction(source, action)) {
      return result;
    }
  }
  const auto index = static_cast<int>(m_host->tabs().indexOf(tab));
  switch (action.tag) {
    case GHOSTTY_ACTION_NEW_TAB:
      openInheritedTab(source);
      return true;
    case GHOSTTY_ACTION_CLOSE_TAB:
      close(action.action.close_tab_mode, tab);
      return true;
    case GHOSTTY_ACTION_MOVE_TAB:
      return move(index, static_cast<int>(action.action.move_tab.amount));
    case GHOSTTY_ACTION_GOTO_TAB:
      return select(static_cast<int>(action.action.goto_tab));
    case GHOSTTY_ACTION_PRESENT_TERMINAL:
      if (tab == nullptr || !tab->present(source)) {
        return false;
      }
      m_host->setCurrentTab(index);
      m_host->presentCurrentTab();
      return true;
    default:
      return std::nullopt;
  }
}

void TabSet::openInheritedTab(const TerminalWidget* source) {
  m_host->openNewTab(source == nullptr
                         ? qhostty::TerminalStart()
                         : qhostty::TerminalStart::inheriting(
                               source, GHOSTTY_SURFACE_CONTEXT_TAB));
}

bool TabSet::select(int target) {
  const int current = m_host->currentTabIndex();
  const int index =
      targetIndex(target, current, static_cast<int>(m_host->tabs().size()));
  if (index < 0 || index == current) {
    return false;
  }
  m_host->setCurrentTab(index);
  return true;
}

bool TabSet::move(int index, int amount) {
  const auto count = static_cast<int>(m_host->tabs().size());
  if (index < 0 || count < 2) {
    return false;
  }
  m_host->moveTab(index, movedIndex(index, amount, count));
  return true;
}

void TabSet::close(TerminalTab* tab) {
  // The host can be deleted during the question.
  const QPointer<TabSet> self = this;
  if (m_host->tabs().contains(tab) &&
      m_app->confirmClose(tab, qhostty::CloseScope::Tab,
                          [tab] { return tab->terminals(); }) &&
      self != nullptr) {
    remove(tab);
  }
}

void TabSet::close(ghostty_action_close_tab_mode_e mode,
                   const TerminalTab* source) {
  const QList<TerminalTab*> all = m_host->tabs();
  const qsizetype sourceIndex = all.indexOf(source);
  // Tabs can close during the question.
  QList<QPointer<TerminalTab>> closing;
  for (qsizetype index = all.size() - 1; index >= 0; --index) {
    const bool other = all.at(index) != source;
    if (mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_OTHER   ? other
        : mode == GHOSTTY_ACTION_CLOSE_TAB_MODE_RIGHT ? index > sourceIndex
                                                      : !other) {
      closing.append(all.at(index));
    }
  }
  if (closing.size() == 1) {
    // Has the question for one tab.
    close(closing.constFirst());
    return;
  }
  const auto terminals = [&closing] {
    QList<TerminalWidget*> all;
    for (const QPointer<TerminalTab>& tab : std::as_const(closing)) {
      if (tab != nullptr) {
        all += tab->terminals();
      }
    }
    return all;
  };
  if (!m_app->confirmClose(m_window, qhostty::CloseScope::Tabs, terminals)) {
    return;
  }
  for (const QPointer<TerminalTab>& tab : std::as_const(closing)) {
    if (tab != nullptr) {
      remove(tab);
    }
  }
}

void TabSet::remove(TerminalTab* tab) {
  if (!m_host->tabs().contains(tab)) {
    return;
  }
  m_host->discardTab(tab);
  closeIfEmpty();
}

void TabSet::closeIfEmpty() {
  if (m_host->tabs().isEmpty()) {
    m_host->closeEmpty();
  }
}

void TabSet::setInputScope(TerminalTab* tab, TerminalTab::InputScope scope) {
  using Scope = TerminalTab::InputScope;
  TabSet* set = tab->tabSet();
  if (set != nullptr &&
      (scope == Scope::Window || tab->inputScope() == Scope::Window)) {
    set->m_inputShared = scope == Scope::Window;
    for (TerminalTab* other : set->m_host->tabs()) {
      other->setInputScope(set->m_inputShared ? Scope::Window
                                              : Scope::Terminal);
    }
  }
  tab->setInputScope(scope);
}

QList<TerminalWidget*> TabSet::inputPeers(const TerminalWidget* terminal) {
  using Scope = TerminalTab::InputScope;
  const TerminalTab* tab = TerminalTab::tabOf(terminal);
  if (tab == nullptr) {
    return {};
  }
  QList<TerminalWidget*> peers;
  if (tab->inputScope() == Scope::Tab) {
    peers = tab->terminals();
  } else if (tab->inputScope() == Scope::Window && tab->tabSet() != nullptr) {
    for (const TerminalTab* other : tab->tabSet()->m_host->tabs()) {
      peers += other->terminals();
    }
  }
  peers.removeIf(
      [terminal](const TerminalWidget* peer) { return peer == terminal; });
  return peers;
}
