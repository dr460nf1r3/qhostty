#include "ContainerRuntime.h"

#include "CommandOptions.h"
#include "DropText.h"

#include <QFileInfo>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace qhostty {
namespace {

QString programName(const QStringList& arguments, qsizetype index = 0) {
  return QFileInfo(arguments.value(index)).fileName();
}

class DistroboxRuntime final : public ContainerRuntime {
 public:
  [[nodiscard]] QString displayName() const override { return u"Distrobox"_s; }

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    // A shell script for each command, such as distrobox-enter.
    const bool isScript = programName(arguments).endsWith("sh"_L1);
    return programName(arguments, isScript ? 1 : 0).startsWith("distrobox"_L1);
  }

  [[nodiscard]] QString enterCommand(
      const QString& container,
      const ContainerEngine& engine) const override {
    return "DBX_CONTAINER_MANAGER="_L1 + engine.program() +
           " distrobox enter "_L1 + container;
  }

  [[nodiscard]] bool isOwner(const QStringList& labels,
                             const ContainerEngine& /*engine*/) const override {
    return labels.contains("manager=distrobox"_L1);
  }

  [[nodiscard]] bool startsContainers() const override { return true; }
};

class ToolboxRuntime final : public ContainerRuntime {
 public:
  [[nodiscard]] QString displayName() const override { return u"Toolbox"_s; }

  [[nodiscard]] bool isProcess(const QStringList& arguments) const override {
    return programName(arguments) == "toolbox"_L1;
  }

  [[nodiscard]] QString enterCommand(
      const QString& container,
      const ContainerEngine& /*engine*/) const override {
    return "toolbox enter "_L1 + container;
  }

  [[nodiscard]] bool isOwner(const QStringList& labels,
                             const ContainerEngine& /*engine*/) const override {
    return labels.contains("com.github.containers.toolbox=true"_L1);
  }

  [[nodiscard]] bool startsContainers() const override { return true; }
};

}  // namespace

QString ContainerRuntime::enteredContainer(
    const QStringList& /*arguments*/) const {
  return {};
}

ContainerEngine::ContainerEngine(QString displayName, QString program)
    : m_displayName(std::move(displayName)), m_program(std::move(program)) {}

QString ContainerEngine::displayName() const {
  return m_displayName;
}

bool ContainerEngine::isProcess(const QStringList& arguments) const {
  return programName(arguments) == m_program;
}

QString ContainerEngine::enterCommand(const QString& container,
                                      const ContainerEngine& engine) const {
  // The image can lack bash, and the description of Ghostty's terminal.
  return engine.m_program +
         " exec -it -e TERM=xterm-256color -e COLORTERM=truecolor "_L1 +
         container + " sh -c "_L1 +
         ghosttyShellQuote(
             u"command -v bash >/dev/null && exec bash; exec sh"_s);
}

bool ContainerEngine::isOwner(const QStringList& /*labels*/,
                              const ContainerEngine& engine) const {
  return this == &engine;
}

QString ContainerEngine::enteredContainer(const QStringList& arguments) const {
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

const QList<const ContainerEngine*>& containerEngines() {
  static const ContainerEngine podman(u"Podman"_s, u"podman"_s);
  static const ContainerEngine docker(u"Docker"_s, u"docker"_s);
  static const QList<const ContainerEngine*> engines{&podman, &docker};
  return engines;
}

const QList<const ContainerRuntime*>& containerRuntimes() {
  static const DistroboxRuntime distrobox;
  static const ToolboxRuntime toolbox;
  static const QList<const ContainerRuntime*> runtimes = [] {
    QList<const ContainerRuntime*> all{&distrobox, &toolbox};
    for (const ContainerEngine* engine : containerEngines()) {
      all.append(engine);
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
