#include "ContainerRuntime.h"

#include "CommandOptions.h"
#include "DropText.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace qhostty {
namespace {

QString programName(const QStringList& arguments, qsizetype index = 0) {
  return QFileInfo(arguments.value(index)).fileName();
}

// Runs the command of the shell, or the default one, in the folder.
QString shellScript(const ContainerShell& shell, const QString& fallback) {
  const QString command = shell.command.isEmpty() ? fallback : shell.command;
  if (shell.directory.isEmpty()) {
    return command;
  }
  // The shell in the container replaces the "~".
  const bool isInHome =
      shell.directory == u'~' || shell.directory.startsWith("~/"_L1);
  const QString folder =
      isInHome ? "~/"_L1 + ghosttyShellQuote(shell.directory.mid(2))
               : ghosttyShellQuote(shell.directory);
  return "cd -- "_L1 + folder + "; "_L1 + command;
}

class DistroboxRuntime final : public ContainerRuntime {
 public:
  [[nodiscard]] QString id() const override { return u"distrobox"_s; }
  [[nodiscard]] QString displayName() const override { return u"Distrobox"_s; }

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    // A shell script for each command, such as distrobox-enter.
    const bool isScript = programName(arguments).endsWith("sh"_L1);
    return programName(arguments, isScript ? 1 : 0).startsWith("distrobox"_L1);
  }

  [[nodiscard]] QString enterCommand(
      const Container& container,
      const ContainerShell& shell) const override {
    QString command = "distrobox enter "_L1 + container.name;
    if (container.source != nullptr) {
      command.prepend("DBX_CONTAINER_MANAGER="_L1 +
                      container.source->program() + u' ');
    }
    return shell.command.isEmpty()
               ? command
               : command + " -- sh -c "_L1 + ghosttyShellQuote(shell.command);
  }

  [[nodiscard]] bool isOwner(const QStringList& labels) const override {
    return labels.contains("manager=distrobox"_L1);
  }

  [[nodiscard]] bool startsContainers() const override { return true; }
  [[nodiscard]] bool sharesHome() const override { return true; }
};

class ToolboxRuntime final : public ContainerRuntime {
 public:
  [[nodiscard]] QString id() const override { return u"toolbox"_s; }
  [[nodiscard]] QString displayName() const override { return u"Toolbox"_s; }

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    return programName(arguments) == "toolbox"_L1;
  }

  [[nodiscard]] QString enterCommand(
      const Container& container,
      const ContainerShell& shell) const override {
    return shell.command.isEmpty()
               ? "toolbox enter "_L1 + container.name
               : "toolbox run --container "_L1 + container.name + " sh -c "_L1 +
                     ghosttyShellQuote(shell.command);
  }

  [[nodiscard]] bool isOwner(const QStringList& labels) const override {
    return labels.contains("com.github.containers.toolbox=true"_L1);
  }

  [[nodiscard]] bool startsContainers() const override { return true; }
  [[nodiscard]] bool sharesHome() const override { return true; }
};

// Podman and Docker have the same commands.
class ContainerEngine final : public ContainerSource {
 public:
  ContainerEngine(QString displayName, QString program)
      : ContainerSource(std::move(displayName), std::move(program)) {}

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    return programName(arguments) == program();
  }

  [[nodiscard]] QString enterCommand(
      const Container& container,
      const ContainerShell& shell) const override {
    // The container can lack the description of Ghostty's terminal.
    QString command =
        program() +
        " exec -it -e TERM=xterm-256color -e COLORTERM=truecolor "_L1;
    if (!shell.user.isEmpty()) {
      command += "--user="_L1 + ghosttyShellQuote(shell.user) + u' ';
    }
    // The image can lack bash.
    return command + container.name + " sh -c "_L1 +
           ghosttyShellQuote(shellScript(
               shell, u"command -v bash >/dev/null && exec bash; exec sh"_s));
  }

  [[nodiscard]] QString enteredContainer(
      const QStringList& arguments) const override {
    const qsizetype command = arguments.indexOf("exec"_L1);
    if (command < 0) {
      return {};
    }
    const CommandOptions options = readOptions(
        arguments, command + 1, "euw"_L1,
        {"cidfile"_L1, "detach-keys"_L1, "env"_L1, "env-file"_L1,
         "preserve-fd"_L1, "preserve-fds"_L1, "user"_L1, "workdir"_L1});
    return arguments.value(options.operand);
  }

  [[nodiscard]] QStringList listArguments() const override {
    return {u"ps"_s, u"--all"_s, u"--format"_s,
            u"{{.Names}}\t{{.State}}\t{{.Labels}}"_s};
  }

  [[nodiscard]] QList<Container> readList(
      const QByteArray& output) const override {
    enum Field : int {
      NameField,
      StateField,
      LabelsField,
      FieldCount,
    };
    QList<Container> containers;
    const QStringList lines =
        QString::fromUtf8(output).split(u'\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
      const QStringList fields = line.split(u'\t');
      if (fields.size() < FieldCount ||
          !isContainerName(fields.at(NameField))) {
        continue;
      }
      const ContainerRuntime& owner = ownerOf(fields.at(LabelsField));
      if (owner.startsContainers() || fields.at(StateField) == "running"_L1) {
        containers.append(Container{fields.at(NameField), &owner, this});
      }
    }
    return containers;
  }

 private:
  // The tool that made the container, else the engine.
  [[nodiscard]] const ContainerRuntime& ownerOf(QString text) const {
    // Podman before 5 prints a map of Go, and Docker a list with commas.
    constexpr QLatin1StringView mapStart("map[");
    const bool isMap = text.startsWith(mapStart);
    if (isMap) {
      text = text.sliced(mapStart.size()).chopped(1).replace(u':', u'=');
    }
    const QStringList labels = text.split(isMap ? u' ' : u',');
    const QList<const ContainerRuntime*>& runtimes = containerRuntimes();
    const auto owner = std::find_if(runtimes.cbegin(), runtimes.cend(),
                                    [&labels](const ContainerRuntime* runtime) {
                                      return runtime->isOwner(labels);
                                    });
    return owner == runtimes.cend() ? *this : **owner;
  }
};

// The containers of systemd-nspawn, which systemd-machined lists.
class NspawnRuntime final : public ContainerSource {
 public:
  NspawnRuntime() : ContainerSource(u"nspawn"_s, u"machinectl"_s) {}

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    return programName(arguments) == program() || isNspawn(arguments);
  }

  [[nodiscard]] QString enterCommand(
      const Container& container,
      const ContainerShell& shell) const override {
    QString command =
        program() +
        " shell --setenv=TERM=xterm-256color --setenv=COLORTERM=truecolor "_L1;
    if (!shell.user.isEmpty()) {
      command += "--uid="_L1 + ghosttyShellQuote(shell.user) + u' ';
    }
    command += container.name;
    // Without a program, it opens the login shell of the user.
    return shell.command.isEmpty() && shell.directory.isEmpty()
               ? command
               : command + " /bin/sh -c "_L1 +
                     ghosttyShellQuote(
                         shellScript(shell, u"exec \"${SHELL:-sh}\" -l"_s));
  }

  [[nodiscard]] QString enteredContainer(
      const QStringList& arguments) const override {
    if (isNspawn(arguments)) {
      return machineOfNspawn(arguments);
    }
    const auto options = [&arguments](qsizetype start) {
      return readOptions(
          arguments, start, "EHMPnops"_L1,
          {"format"_L1, "host"_L1, "kill-whom"_L1, "lines"_L1, "machine"_L1,
           "max-addresses"_L1, "output"_L1, "property"_L1, "runner"_L1,
           "setenv"_L1, "signal"_L1, "uid"_L1, "verify"_L1});
    };
    const qsizetype verb = options(1).operand;
    if (arguments.value(verb) != "shell"_L1 &&
        arguments.value(verb) != "login"_L1) {
      return {};
    }
    const QString name =
        arguments.value(options(verb + 1).operand).section(u'@', -1);
    // This computer.
    return name == ".host"_L1 ? QString() : name;
  }

  [[nodiscard]] QStringList listArguments() const override {
    // Newer versions of systemd ask for a password to show the system of a
    // container. The dialog would close the menu that shows the list.
    return {u"list"_s, u"--full"_s, u"--no-legend"_s, u"--no-pager"_s,
            u"--no-ask-password"_s};
  }

  [[nodiscard]] QList<Container> readList(
      const QByteArray& output) const override {
    enum Field : int {
      NameField,
      ClassField,
      ServiceField,
      FieldCount,
    };
    QList<Container> containers;
    // The list also has virtual machines and the containers of other programs.
    const QStringList lines =
        QString::fromUtf8(output).split(u'\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
      const QStringList fields =
          line.simplified().split(u' ', Qt::SkipEmptyParts);
      if (fields.size() >= FieldCount &&
          isContainerName(fields.at(NameField)) &&
          fields.at(ClassField) == "container"_L1 &&
          fields.at(ServiceField) == nspawnName) {
        containers.append(Container{fields.at(NameField), this, this});
      }
    }
    return containers;
  }

  [[nodiscard]] bool isAvailable() const override {
    // The program is a part of systemd, so almost each computer has it.
    return ContainerSource::isAvailable() &&
           !QDir(u"/run/systemd/machines"_s).isEmpty();
  }

 private:
  static constexpr QLatin1StringView nspawnName{"systemd-nspawn"};

  [[nodiscard]] static bool isNspawn(const QStringList& arguments) {
    return programName(arguments) == nspawnName;
  }

  // Without a name, the container has the name of its folder or image.
  [[nodiscard]] static QString machineOfNspawn(const QStringList& arguments) {
    const CommandOptions options = readOptions(arguments, 1, "DELMSZipu"_L1,
                                               {"bind"_L1,
                                                "bind-ro"_L1,
                                                "bind-user"_L1,
                                                "capability"_L1,
                                                "chdir"_L1,
                                                "console"_L1,
                                                "directory"_L1,
                                                "drop-capability"_L1,
                                                "hostname"_L1,
                                                "image"_L1,
                                                "link-journal"_L1,
                                                "machine"_L1,
                                                "network-bridge"_L1,
                                                "network-interface"_L1,
                                                "network-ipvlan"_L1,
                                                "network-macvlan"_L1,
                                                "network-veth-extra"_L1,
                                                "network-zone"_L1,
                                                "overlay"_L1,
                                                "overlay-ro"_L1,
                                                "port"_L1,
                                                "property"_L1,
                                                "resolv-conf"_L1,
                                                "setenv"_L1,
                                                "settings"_L1,
                                                "slice"_L1,
                                                "system-call-filter"_L1,
                                                "template"_L1,
                                                "timezone"_L1,
                                                "tmpfs"_L1,
                                                "uid"_L1,
                                                "uuid"_L1});
    for (const auto& [letter, name] :
         {std::pair(u"M", u"machine"), std::pair(u"D", u"directory"),
          std::pair(u"i", u"image")}) {
      const QString value = options.value(letter) + options.value(name);
      if (!value.isEmpty()) {
        constexpr QLatin1StringView imageSuffix(".raw");
        QString last = QFileInfo(QDir::cleanPath(value)).fileName();
        if (last.endsWith(imageSuffix)) {
          last.chop(imageSuffix.size());
        }
        return isContainerName(last) ? last : QString();
      }
    }
    return {};
  }
};

}  // namespace

bool isContainerName(const QString& name) {
  static const QRegularExpression valid(
      QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9_.-]*\z)"));
  return valid.match(name).hasMatch();
}

bool ContainerRuntime::isOwner(const QStringList& /*labels*/) const {
  return false;
}

QString ContainerRuntime::enteredContainer(
    const QStringList& /*arguments*/) const {
  return {};
}

ContainerSource::ContainerSource(QString displayName, QString program)
    : m_displayName(std::move(displayName)), m_program(std::move(program)) {}

bool ContainerSource::isAvailable() const {
  return !QStandardPaths::findExecutable(m_program).isEmpty();
}

const QList<const ContainerSource*>& containerSources() {
  static const ContainerEngine podman(u"Podman"_s, u"podman"_s);
  static const ContainerEngine docker(u"Docker"_s, u"docker"_s);
  static const NspawnRuntime nspawn;
  static const QList<const ContainerSource*> sources{&podman, &docker, &nspawn};
  return sources;
}

const QList<const ContainerRuntime*>& containerRuntimes() {
  static const DistroboxRuntime distrobox;
  static const ToolboxRuntime toolbox;
  static const QList<const ContainerRuntime*> runtimes = [] {
    QList<const ContainerRuntime*> all{&distrobox, &toolbox};
    for (const ContainerSource* source : containerSources()) {
      all.append(source);
    }
    return all;
  }();
  return runtimes;
}

const ContainerRuntime* runtimeOfProcess(const QStringList& arguments) {
  const QList<const ContainerRuntime*>& runtimes = containerRuntimes();
  const auto runtime = std::find_if(runtimes.cbegin(), runtimes.cend(),
                                    [&arguments](const auto* candidate) {
                                      return candidate->isProcess(arguments);
                                    });
  return runtime == runtimes.cend() ? nullptr : *runtime;
}

}  // namespace qhostty
