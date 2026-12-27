#include "TerminalProcess.h"

#include "ContainerRuntime.h"
#include "DropText.h"
#include "SshLink.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QStringList>

#include <algorithm>

#include <unistd.h>

namespace qhostty {
namespace {

// Of the search in the children of a process.
constexpr int maximumDepth = 8;

QByteArray readProcess(int pid, const char* name) {
  QFile file(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(name)));
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int parentPid(int pid) {
  // "pid (name) state ppid …", and the name can contain anything.
  const QByteArray stat = readProcess(pid, "stat");
  return stat.mid(stat.lastIndexOf(')') + 2).split(' ').value(1).toInt();
}

QStringList commandLine(int pid) {
  QByteArray line = readProcess(pid, "cmdline");
  if (line.endsWith('\0')) {
    line.chop(1);
  }
  QStringList arguments;
  if (!line.isEmpty()) {
    for (const QByteArray& argument : line.split('\0')) {
      arguments.append(QString::fromLocal8Bit(argument));
    }
  }
  return arguments;
}

bool runsAsRoot(int pid) {
  // "Uid: real effective saved filesystem"
  for (const QByteArray& line : readProcess(pid, "status").split('\n')) {
    if (line.startsWith("Uid:")) {
      return line.simplified().split(' ').value(2) == "0";
    }
  }
  return false;
}

int foregroundPid(ghostty_surface_t surface) {
  return surface == nullptr
             ? 0
             : static_cast<int>(ghostty_surface_foreground_pid(surface));
}

int firstChild(int pid) {
  const QByteArray name = "task/" + QByteArray::number(pid) + "/children";
  return readProcess(pid, name.constData()).split(' ').constFirst().toInt();
}

// The container that the program enters, or that a child of a tool enters.
void findContainer(int pid, TabPlace& place) {
  const ContainerRuntime* first = nullptr;
  for (int depth = 0; depth < maximumDepth && pid > 0; ++depth) {
    const QStringList arguments = commandLine(pid);
    const ContainerRuntime* runtime = runtimeOfProcess(arguments);
    if (runtime == nullptr && processName(pid) != QStringLiteral("sudo")) {
      return;
    }
    first = first != nullptr ? first : runtime;
    if (const QString name = runtime != nullptr
                                 ? runtime->enteredContainer(arguments)
                                 : QString();
        !name.isEmpty()) {
      place.container = {name, first};
      return;
    }
    // Before it enters the container, it runs other programs.
    place.startsContainer = first != nullptr && first->startsContainers();
    pid = firstChild(pid);
  }
}

// The program that a "sh -c" in the foreground waits for. Both are in the
// foreground, because such a shell has no job control.
int programPid(int pid) {
  for (int depth = 0; depth < maximumDepth; ++depth) {
    if (readProcess(pid, "cmdline").split('\0').value(1) != "-c") {
      break;
    }
    const int child = firstChild(pid);
    if (child <= 0) {
      break;
    }
    pid = child;
  }
  return pid;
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
  QStringList arguments;
  for (const QString& text : pid ? commandLine(*pid) : QStringList()) {
    const bool harmless = !text.isEmpty() && ghosttyShellEscape(text) == text;
    arguments.append(harmless ? text : ghosttyShellQuote(text));
  }
  return arguments.join(u' ');
}

std::optional<SshLink> foregroundSsh(ghostty_surface_t surface) {
  const int foreground = foregroundPid(surface);
  return foreground <= 0
             ? std::nullopt
             : SshLink::fromArguments(commandLine(programPid(foreground)));
}

TabPlace foregroundPlace(ghostty_surface_t surface) {
  const int foreground = foregroundPid(surface);
  if (foreground <= 0) {
    return {};
  }
  const int pid = programPid(foreground);
  const std::optional<SshLink> link = SshLink::fromArguments(commandLine(pid));
  if (!link) {
    TabPlace place{{},
                   {},
                   runsAsRoot(pid),
                   qEnvironmentVariable("USER"),
                   processName(pid)};
    findContainer(pid, place);
    return place;
  }
  return {link->host,
          {},
          link->user == QStringLiteral("root"),
          link->user,
          processName(pid)};
}

QString shellDirectory(ghostty_surface_t surface) {
  const int pid = shellPid(surface);
  return pid <= 0 ? QString()
                  : QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid))
                        .symLinkTarget();
}

}  // namespace qhostty
