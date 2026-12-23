#pragma once

#include <QHash>
#include <QObject>

#include <optional>

// Shows the progress of the terminals (OSC 9;4) on the taskbar icon, with
// the Unity launcher D-Bus signal that Plasma and other docks support.
class LauncherProgress final : public QObject {
  Q_OBJECT

 public:
  using QObject::QObject;
  ~LauncherProgress() override;

  // The percentage of a terminal, or nothing to remove it.
  void set(const void* terminal, std::optional<int> percent);
  // The average of all terminals with progress.
  [[nodiscard]] std::optional<double> total() const;

 private:
  void send();

  QHash<const void*, int> m_percent;
  std::optional<double> m_sent;
};
