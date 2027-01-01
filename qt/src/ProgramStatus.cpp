#include "ProgramStatus.h"

#include "TerminalWidget.h"
#include "TextLimit.h"

#include <QChar>
#include <QCoreApplication>
#include <QMutexLocker>

#include <algorithm>
#include <utility>

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("ProgramStatus", text);
}

QString textOf(const char* bytes, uintptr_t length) {
  return QString::fromUtf8(bytes, static_cast<qsizetype>(length));
}

// The program chooses this text. Some invisible characters change the
// direction of the text after them.
QString shownText(QString text) {
  constexpr qsizetype longest = 96;
  text.removeIf([](QChar character) {
    return character.category() == QChar::Other_Format;
  });
  text = text.simplified();
  return text.size() > longest ? limitedText(text, longest) + u'…' : text;
}

QString stateText(const ProgramStatus& status) {
  switch (status.state) {
    case GHOSTTY_PROGRAM_STATE_WORKING:
      return label(QT_TRANSLATE_NOOP("ProgramStatus", "Working"));
    case GHOSTTY_PROGRAM_STATE_DONE:
      return label(QT_TRANSLATE_NOOP("ProgramStatus", "Done"));
    case GHOSTTY_PROGRAM_STATE_ERROR:
      return label(QT_TRANSLATE_NOOP("ProgramStatus", "Failed"));
    case GHOSTTY_PROGRAM_STATE_BLOCKED:
      switch (status.kind) {
        case GHOSTTY_PROGRAM_KIND_PERMISSION:
          return label(
              QT_TRANSLATE_NOOP("ProgramStatus", "Waiting for Approval"));
        case GHOSTTY_PROGRAM_KIND_QUESTION:
          return label(
              QT_TRANSLATE_NOOP("ProgramStatus", "Waiting for an Answer"));
        case GHOSTTY_PROGRAM_KIND_AUTH:
          return label(QT_TRANSLATE_NOOP("ProgramStatus", "Waiting for Login"));
        case GHOSTTY_PROGRAM_KIND_NONE:
          break;
      }
      return label(QT_TRANSLATE_NOOP("ProgramStatus", "Waiting for Input"));
    case GHOSTTY_PROGRAM_STATE_IDLE:
    case GHOSTTY_PROGRAM_STATE_CLEAR:
      break;
  }
  return {};
}

// Runs in the thread of the terminal, which ends before the widget.
void receiveReport(void* userdata, const ghostty_program_status_s* report) {
  auto* terminal = static_cast<TerminalWidget*>(userdata);
  if (terminal != nullptr) {
    terminal->reportProgram(ProgramStatus::fromReport(*report));
  }
}

}  // namespace

ProgramStatus ProgramStatus::fromReport(
    const ghostty_program_status_s& report) {
  return {
      .state = report.state,
      .kind = report.kind,
      .progress =
          report.progress < 0 ? std::nullopt : std::optional(report.progress),
      .id = textOf(report.id, report.id_len),
      .title = textOf(report.title, report.title_len),
      .message = textOf(report.message, report.message_len),
  };
}

bool ProgramStatus::isResult() const {
  return state == GHOSTTY_PROGRAM_STATE_DONE ||
         state == GHOSTTY_PROGRAM_STATE_ERROR;
}

CommandStatus ProgramStatus::commandStatus() const {
  switch (state) {
    case GHOSTTY_PROGRAM_STATE_WORKING:
      return CommandStatus::Working;
    case GHOSTTY_PROGRAM_STATE_DONE:
      return CommandStatus::Succeeded;
    case GHOSTTY_PROGRAM_STATE_ERROR:
      return CommandStatus::Failed;
    case GHOSTTY_PROGRAM_STATE_BLOCKED:
      return CommandStatus::Waiting;
    case GHOSTTY_PROGRAM_STATE_IDLE:
    case GHOSTTY_PROGRAM_STATE_CLEAR:
      break;
  }
  return CommandStatus::None;
}

std::optional<ghostty_action_progress_report_s> ProgramStatus::progressReport()
    const {
  if (!progress || (state != GHOSTTY_PROGRAM_STATE_WORKING &&
                    state != GHOSTTY_PROGRAM_STATE_BLOCKED)) {
    return std::nullopt;
  }
  return ghostty_action_progress_report_s{
      .state = state == GHOSTTY_PROGRAM_STATE_BLOCKED
                   ? GHOSTTY_PROGRESS_STATE_PAUSE
                   : GHOSTTY_PROGRESS_STATE_SET,
      .progress = static_cast<int8_t>(*progress),
  };
}

QString ProgramStatus::text() const {
  QString result = stateText(*this);
  if (result.isEmpty()) {
    return result;
  }
  if (progress) {
    result = label(QT_TRANSLATE_NOOP("ProgramStatus", "%1 (%2%)"))
                 .arg(result)
                 .arg(*progress);
  }
  // The terminal already shows the title of the program itself.
  const QString task = id.isEmpty() ? QString() : shownText(title);
  const QString details = shownText(message);
  if (!task.isEmpty()) {
    result += u'\n' + task;
  }
  if (!details.isEmpty()) {
    result += u'\n' + details;
  }
  return result;
}

void ProgramStatuses::apply(const ProgramStatus& report) {
  // The protocol wants space for at least 64.
  constexpr qsizetype maximum = 64;
  const bool clears = report.state == GHOSTTY_PROGRAM_STATE_CLEAR;
  const QString parts = report.id + u'/';
  m_statuses.removeIf([&](const ProgramStatus& status) {
    return status.id == report.id ||
           (clears && (report.id.isEmpty() || status.id.startsWith(parts)));
  });
  if (clears) {
    return;
  }
  if (m_statuses.size() >= maximum) {
    m_statuses.removeFirst();
  }
  m_statuses.append(report);
}

bool ProgramStatuses::removeUnfinished() {
  return m_statuses.removeIf([](const ProgramStatus& status) {
    return !status.isResult();
  }) > 0;
}

bool ProgramStatuses::removeResults() {
  return m_statuses.removeIf(
             [](const ProgramStatus& status) { return status.isResult(); }) > 0;
}

const ProgramStatus* ProgramStatuses::mostImportant() const {
  // The last one of several equal ones.
  const auto found = std::max_element(
      m_statuses.crbegin(), m_statuses.crend(),
      [](const ProgramStatus& first, const ProgramStatus& second) {
        return first.commandStatus() < second.commandStatus();
      });
  return found == m_statuses.crend() ? nullptr : &*found;
}

bool ProgramReports::add(const ProgramStatus& report) {
  constexpr qsizetype maximum = 256;
  const QMutexLocker locker(&m_mutex);
  const bool wasEmpty = m_reports.isEmpty();
  // A report replaces the one before it. Only another clear replaces a clear,
  // because that also removes the parts of the task.
  const bool clears = report.state == GHOSTTY_PROGRAM_STATE_CLEAR;
  m_reports.removeIf([&](const ProgramStatus& old) {
    return old.id == report.id &&
           (clears || old.state != GHOSTTY_PROGRAM_STATE_CLEAR);
  });
  if (m_reports.size() >= maximum) {
    m_reports.removeFirst();
  }
  m_reports.append(report);
  return wasEmpty;
}

QList<ProgramStatus> ProgramReports::take() {
  const QMutexLocker locker(&m_mutex);
  return std::exchange(m_reports, {});
}

void installProgramStatusCallback() {
  ghostty_set_program_status_cb(&receiveReport);
}

}  // namespace qhostty
