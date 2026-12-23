#pragma once

#include <QObject>
#include <QSet>

#include <optional>

class QTimer;
class TerminalWidget;

// Keeps the computer awake while a command runs in one of the terminals,
// through the power management service of the desktop.
class SleepInhibitor final : public QObject {
  Q_OBJECT

 public:
  explicit SleepInhibitor(QObject* parent = nullptr);

  // False if the desktop has no such service.
  [[nodiscard]] static bool isAvailable();
  [[nodiscard]] bool watches(TerminalWidget* terminal) const {
    return m_terminals.contains(terminal);
  }
  // Remove a terminal before its destruction.
  void setWatched(TerminalWidget* terminal, bool watched);

 private:
  void update();
  void inhibit();
  void release();

  QSet<TerminalWidget*> m_terminals;
  QTimer* m_timer;
  std::optional<uint> m_cookie = std::nullopt;
  bool m_wanted = false;
  bool m_waiting = false;
};
