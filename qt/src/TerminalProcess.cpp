#include "TerminalProcess.h"

#include "DropText.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QStringList>

#include <algorithm>

#include <unistd.h>

namespace qhostty {
namespace {

QByteArray readProcess(int pid, const char* name) {
  QFile file(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(name)));
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int parentPid(int pid) {
  // "pid (name) state ppid …", and the name can contain anything.
  const QByteArray stat = readProcess(pid, "stat");
  return stat.mid(stat.lastIndexOf(')') + 2).split(' ').value(1).toInt();
}

int foregroundPid(ghostty_surface_t surface) {
  return surface == nullptr
             ? 0
             : static_cast<int>(ghostty_surface_foreground_pid(surface));
}

}  // namespace

int shellPid(ghostty_surface_t surface) {
  const int foreground = foregroundPid(surface);
  if (foreground <= 0) {
    return 0;
  }
  // The shell leads the session of the terminal, or is a child of the
  // "sh -c" with which Ghostty starts it.
  const int leader = (std::max)(static_cast<int>(getsid(foreground)), 0);
  if (readProcess(leader, "cmdline").split('\0').value(1) != "-c") {
    return leader;
  }
  for (int pid = foreground; pid > 1 && pid != leader;) {
    const int parent = parentPid(pid);
    if (parent == leader) {
      return pid;
    }
    pid = parent;
  }
  return leader;
}

std::optional<int> commandPid(ghostty_surface_t surface) {
  const int shell = shellPid(surface);
  const int foreground = foregroundPid(surface);
  return shell > 0 && foreground != shell ? std::optional(foreground)
                                          : std::nullopt;
}

bool isShellIdle(ghostty_surface_t surface) {
  const int shell = shellPid(surface);
  return shell > 0 && foregroundPid(surface) == shell;
}

QString processName(int pid) {
  return QString::fromLocal8Bit(readProcess(pid, "comm")).trimmed();
}

QString runningCommand(ghostty_surface_t surface) {
  const std::optional<int> pid = commandPid(surface);
  QByteArray line = pid ? readProcess(*pid, "cmdline") : QByteArray();
  if (line.endsWith('\0')) {
    line.chop(1);
  }
  if (line.isEmpty()) {
    return {};
  }
  QStringList arguments;
  for (const QByteArray& argument : line.split('\0')) {
    const QString text = QString::fromLocal8Bit(argument);
    const bool harmless = !text.isEmpty() && ghosttyShellEscape(text) == text;
    arguments.append(harmless ? text : ghosttyShellQuote(text));
  }
  return arguments.join(u' ');
}

QString shellDirectory(ghostty_surface_t surface) {
  const int pid = shellPid(surface);
  return pid <= 0 ? QString()
                  : QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid))
                        .symLinkTarget();
}

}  // namespace qhostty
