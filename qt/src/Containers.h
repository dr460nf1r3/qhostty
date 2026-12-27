#pragma once

#include "TabColors.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

#include <optional>

namespace qhostty {

class ContainerRuntime;
class ContainerSource;

// The shell that a terminal opens in a container.
struct ContainerShell {
  // Runs instead of the shell. Can be empty, as the other fields.
  QString command = {};
  // In the container. A runtime that shares the home folder uses the one of the
  // terminal.
  QString directory = {};
  // Not for a runtime that shares the home folder.
  QString user = {};
};

struct Container {
  QString name;
  // The runtimes live as long as the program.
  const ContainerRuntime* runtime = nullptr;
  // The program that listed it. Can be null.
  const ContainerSource* source = nullptr;

  // For example "Distrobox: fedora".
  [[nodiscard]] QString displayName() const;
  // The same color each time for the same name.
  [[nodiscard]] TabColorRole colorRole() const;
  // The shell command that opens the shell in it.
  [[nodiscard]] QString enterCommand(const ContainerShell& shell) const;
  // For the settings.
  [[nodiscard]] QString id() const;
  [[nodiscard]] static std::optional<Container> fromId(const QString& id);

  bool operator==(const Container&) const = default;
};

// Asks the installed programs for the containers that a terminal can enter.
class ContainerList final : public QObject {
  Q_OBJECT

 public:
  explicit ContainerList(QObject* parent = nullptr);

  // Whether there can be containers.
  [[nodiscard]] static bool isAvailable();
  // Asks again, unless an answer is still missing.
  void refresh();
  [[nodiscard]] const QList<Container>& containers() const {
    return m_containers;
  }
  // False until the first answer.
  [[nodiscard]] bool isKnown() const { return m_known; }

 signals:
  void changed();

 private:
  void ask(const ContainerSource& source);
  void finish(const QList<Container>& found);

  QList<Container> m_containers;
  QList<Container> m_found;
  int m_pending = 0;
  bool m_known = false;
};

}  // namespace qhostty
