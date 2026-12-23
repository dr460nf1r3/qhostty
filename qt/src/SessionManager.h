#pragma once

#include <QJsonArray>
#include <QList>

#include <ghostty_ext.h>

class MainWindow;

// Decides when the windows are saved for the next session, and when the
// saved ones are forgotten. See window-save-state.
class SessionManager final {
 public:
  // The windows of the last session. Only the first call returns them.
  [[nodiscard]] QJsonArray takeSavedWindows(ghostty_config_t config);

  // Call before a window closes. The list still contains it.
  void windowClosing(ghostty_config_t config,
                     const QList<MainWindow*>& windows,
                     const MainWindow* closing);
  // Call before all windows close on request of the user.
  void allWindowsClosing(ghostty_config_t config,
                         const QList<MainWindow*>& windows);
  void windowOpened();
  void save(ghostty_config_t config, const QList<MainWindow*>& windows);

 private:
  bool m_restored = false;
  bool m_allClosing = false;
  // The number of saved windows, while they close one by one.
  qsizetype m_savedWindows = 0;
};
