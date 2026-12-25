#pragma once

#include <QElapsedTimer>
#include <QObject>

class QTimer;
class TerminalWidget;

// Watches a terminal for new output (activity) or for no new output after
// output (silence), as Konsole does. It compares the shown text once per
// second, so cursor blinking is not activity.
class OutputMonitor final : public QObject {
  Q_OBJECT

 public:
  static constexpr int silenceSeconds = 10;

  explicit OutputMonitor(TerminalWidget* terminal);

  [[nodiscard]] bool isActivityEnabled() const { return m_activity; }
  void setActivityEnabled(bool enabled);
  [[nodiscard]] bool isSilenceEnabled() const { return m_silence; }
  void setSilenceEnabled(bool enabled);
  // While the tab is in the background, the first output emits a signal.
  void setBackground(bool background);
  // Call when the user looks at the terminal. The next alerts need new
  // output first.
  void reset();

 signals:
  void backgroundOutput();
  void activity();
  void silence();

 private:
  void poll();
  void updateTimer();

  TerminalWidget* m_terminal;
  QTimer* m_timer;
  QElapsedTimer m_lastChange;
  size_t m_hash = 0;
  bool m_activity = false;
  bool m_silence = false;
  // Until the first output.
  bool m_background = false;
  bool m_activityAlerted = false;
  bool m_silenceArmed = false;
};
