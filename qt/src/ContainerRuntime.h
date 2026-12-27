#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace qhostty {

class ContainerEngine;

// A program that opens a shell in a container. To support another one, derive
// from this class and add it to containerRuntimes().
class ContainerRuntime {
 public:
  ContainerRuntime(const ContainerRuntime&) = delete;
  ContainerRuntime& operator=(const ContainerRuntime&) = delete;
  ContainerRuntime(ContainerRuntime&&) = delete;
  ContainerRuntime& operator=(ContainerRuntime&&) = delete;
  virtual ~ContainerRuntime() = default;

  // For the user, for example "Distrobox".
  [[nodiscard]] virtual QString displayName() const = 0;
  // Whether a process with this command line is the runtime.
  [[nodiscard]] virtual bool isProcess(const QStringList& arguments) const = 0;
  // The shell command that opens a shell. The engine has the container.
  [[nodiscard]] virtual QString enterCommand(
      const QString& container,
      const ContainerEngine& engine) const = 0;
  // Whether it made a container that has these labels in the engine.
  [[nodiscard]] virtual bool isOwner(const QStringList& labels,
                                     const ContainerEngine& engine) const = 0;
  // Whether it starts a container that does not run.
  [[nodiscard]] virtual bool startsContainers() const = 0;
  // The container that the process enters. Empty if another process does it.
  [[nodiscard]] virtual QString enteredContainer(
      const QStringList& arguments) const;

 protected:
  ContainerRuntime() = default;
};

// A runtime that has containers of its own, with the commands of Docker.
class ContainerEngine final : public ContainerRuntime {
 public:
  ContainerEngine(QString displayName, QString program);

  [[nodiscard]] const QString& program() const { return m_program; }

  [[nodiscard]] QString displayName() const override;
  [[nodiscard]] bool isProcess(const QStringList& arguments) const override;
  [[nodiscard]] QString enterCommand(
      const QString& container,
      const ContainerEngine& engine) const override;
  [[nodiscard]] bool isOwner(const QStringList& labels,
                             const ContainerEngine& engine) const override;
  [[nodiscard]] bool startsContainers() const override { return false; }
  [[nodiscard]] QString enteredContainer(
      const QStringList& arguments) const override;

 private:
  QString m_displayName;
  QString m_program;
};

[[nodiscard]] const QList<const ContainerEngine*>& containerEngines();
// The engines are last, because they own each container.
[[nodiscard]] const QList<const ContainerRuntime*>& containerRuntimes();
// The runtime that the process is, or null.
[[nodiscard]] const ContainerRuntime* runtimeOfProcess(
    const QStringList& arguments);

}  // namespace qhostty
