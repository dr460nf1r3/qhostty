#pragma once

#include "Containers.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace qhostty {

// A program that opens a shell in a container. To support another one, derive
// from this class and add it to containerRuntimes().
class ContainerRuntime {
 public:
  ContainerRuntime(const ContainerRuntime&) = delete;
  ContainerRuntime& operator=(const ContainerRuntime&) = delete;
  ContainerRuntime(ContainerRuntime&&) = delete;
  ContainerRuntime& operator=(ContainerRuntime&&) = delete;
  virtual ~ContainerRuntime() = default;

  // For the settings.
  [[nodiscard]] virtual QString id() const = 0;
  // For the user, for example "Distrobox".
  [[nodiscard]] virtual QString displayName() const = 0;
  // Whether a process with this command line is the runtime.
  [[nodiscard]] virtual bool isProcess(const QStringList& arguments) const = 0;
  // The shell command that opens the shell in a container of this runtime.
  [[nodiscard]] virtual QString enterCommand(
      const Container& container,
      const ContainerShell& shell) const = 0;
  // Whether it made a container that has these labels.
  [[nodiscard]] virtual bool isOwner(const QStringList& labels) const;
  // Whether it starts a container that does not run.
  [[nodiscard]] virtual bool startsContainers() const { return false; }
  // Whether the container has the user and the home folder of this computer.
  [[nodiscard]] virtual bool sharesHome() const { return false; }
  // The container that the process enters. Empty if another process does it.
  [[nodiscard]] virtual QString enteredContainer(
      const QStringList& arguments) const;

 protected:
  ContainerRuntime() = default;
};

// A runtime that lists the containers, its own and those of other runtimes.
class ContainerSource : public ContainerRuntime {
 public:
  // The program that makes the list.
  [[nodiscard]] const QString& program() const { return m_program; }
  [[nodiscard]] virtual QStringList listArguments() const = 0;
  // The containers that a terminal can enter, from the output of the program.
  [[nodiscard]] virtual QList<Container> readList(
      const QByteArray& output) const = 0;
  // Whether there can be containers.
  [[nodiscard]] virtual bool isAvailable() const;

  [[nodiscard]] QString id() const override { return m_program; }
  [[nodiscard]] QString displayName() const override { return m_displayName; }

 protected:
  ContainerSource(QString displayName, QString program);

 private:
  QString m_displayName;
  QString m_program;
};

// Whether the name can be a part of a shell command.
[[nodiscard]] bool isContainerName(const QString& name);

[[nodiscard]] const QList<const ContainerSource*>& containerSources();
// Also the sources.
[[nodiscard]] const QList<const ContainerRuntime*>& containerRuntimes();
// The runtime that the process is, or null.
[[nodiscard]] const ContainerRuntime* runtimeOfProcess(
    const QStringList& arguments);

}  // namespace qhostty
