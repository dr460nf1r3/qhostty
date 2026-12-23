#include "SessionManager.h"

#include "MainWindow.h"
#include "SessionStore.h"

#include <QGuiApplication>

#include <algorithm>
#include <utility>

using qhostty::SessionStore;

namespace {

SessionStore store() {
  return SessionStore(QGuiApplication::desktopFileName());
}

}  // namespace

QJsonArray SessionManager::takeSavedWindows(ghostty_config_t config) {
  if (std::exchange(m_restored, true)) {
    return {};
  }
  const QJsonArray saved = store().take();
  return SessionStore::mode(config) == SessionStore::Mode::Never ? QJsonArray()
                                                                 : saved;
}

void SessionManager::windowOpened() {
  m_savedWindows = 0;
  m_allClosing = false;
}

void SessionManager::windowClosing(ghostty_config_t config,
                                   const QList<MainWindow*>& windows,
                                   const MainWindow* closing) {
  if (SessionStore::desktopSessionEnds()) {
    save(config, windows);
    return;
  }
  if (m_allClosing) {
    return;
  }
  // The logout was canceled, or there was none.
  m_savedWindows = 0;
  const bool last = std::none_of(
      windows.cbegin(), windows.cend(), [closing](const MainWindow* window) {
        return window != closing && !window->isQuickTerminal();
      });
  if (last && SessionStore::mode(config) == SessionStore::Mode::Always) {
    save(config, windows);
  } else if (last) {
    store().remove();
  }
}

void SessionManager::allWindowsClosing(ghostty_config_t config,
                                       const QList<MainWindow*>& windows) {
  m_allClosing = true;
  if (SessionStore::mode(config) == SessionStore::Mode::Always) {
    m_savedWindows = 0;
    save(config, windows);
  } else if (!SessionStore::desktopSessionEnds()) {
    store().remove();
  }
}

void SessionManager::save(ghostty_config_t config,
                          const QList<MainWindow*>& windows) {
  if (SessionStore::mode(config) == SessionStore::Mode::Never) {
    return;
  }
  QJsonArray states;
  for (const MainWindow* window : windows) {
    if (!window->isQuickTerminal()) {
      states.append(window->saveState());
    }
  }
  // The other windows are already closed.
  if (states.size() < m_savedWindows) {
    return;
  }
  store().save(states);
  m_savedWindows = states.size();
}
