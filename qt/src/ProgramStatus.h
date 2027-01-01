#pragma once

#include "TabColors.h"

#include <QList>
#include <QMutex>
#include <QString>

#include <ghostty_ext.h>

#include <optional>

namespace qhostty {

// What a program tells about itself or one of its tasks, with OSC 7501.
struct ProgramStatus {
  [[nodiscard]] static ProgramStatus fromReport(
      const ghostty_program_status_s& report);

  // Done or failed. The user has to see it only once.
  [[nodiscard]] bool isResult() const;
  [[nodiscard]] CommandStatus commandStatus() const;
  // For the progress bar. Nothing if the program reports no percentage.
  [[nodiscard]] std::optional<ghostty_action_progress_report_s> progressReport()
      const;
  // For the user, with the message of the program.
  [[nodiscard]] QString text() const;

  ghostty_program_state_e state = GHOSTTY_PROGRAM_STATE_IDLE;
  ghostty_program_kind_e kind = GHOSTTY_PROGRAM_KIND_NONE;
  // In percent.
  std::optional<int> progress = std::nullopt;
  // Empty for the program itself. A slash separates a task from its parts.
  QString id = {};
  QString title = {};
  QString message = {};

  friend bool operator==(const ProgramStatus&, const ProgramStatus&) = default;
};

// The present status of the programs in a terminal and of their tasks.
class ProgramStatuses final {
 public:
  void apply(const ProgramStatus& report);
  void clear() { m_statuses.clear(); }
  // The program ended or the user saw the results. True if this removed some.
  bool removeUnfinished();
  bool removeResults();
  // The one that the user has to know first, or null.
  [[nodiscard]] const ProgramStatus* mostImportant() const;

 private:
  // The last report is at the end.
  QList<ProgramStatus> m_statuses;
};

// Takes reports from the thread of the terminal to the main thread. A program
// can report faster than the main thread reads, so this drops old reports.
class ProgramReports final {
 public:
  // True if the main thread has to take the reports.
  [[nodiscard]] bool add(const ProgramStatus& report);
  [[nodiscard]] QList<ProgramStatus> take();

 private:
  QMutex m_mutex;
  QList<ProgramStatus> m_reports;
};

// Sends the reports of all terminals to TerminalWidget::programReported.
void installProgramStatusCallback();

}  // namespace qhostty
