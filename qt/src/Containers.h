#pragma once

#include "TabColors.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

namespace qhostty {

class ContainerEngine;
class ContainerRuntime;

struct Container {
  QString name;
  // The runtimes live as long as the program.
  const ContainerRuntime* runtime = nullptr;

  // For example "Distrobox: fedora".
  [[nodiscard]] QString displayName() const;
  // The same color each time for the same name.
  [[nodiscard]] TabColorRole colorRole() const;

  bool operator==(const Container&) const = default;
};

// A container that a terminal can enter.
struct ListedContainer {
  Container container;
  // The shell command that opens a shell in it.
  QString command;

  bool operator==(const ListedContainer&) const = default;
};

// Reads what the engine prints for ContainerList.
[[nodiscard]] QList<ListedContainer> readContainers(
    const QByteArray& output,
    const ContainerEngine& engine);

// Asks the engines for the containers of the user.
class ContainerList final : public QObject {
  Q_OBJECT

 public:
  explicit ContainerList(QObject* parent = nullptr);

  // False if no engine is installed.
  [[nodiscard]] static bool isAvailable();
  // Asks again, unless an answer is still missing.
  void refresh();
  [[nodiscard]] const QList<ListedContainer>& containers() const {
    return m_containers;
  }
  // False until the first answer.
  [[nodiscard]] bool isKnown() const { return m_known; }

 signals:
  void changed();

 private:
  void ask(const ContainerEngine& engine);
  void finish(const QList<ListedContainer>& found);

  QList<ListedContainer> m_containers;
  QList<ListedContainer> m_found;
  int m_pending = 0;
  bool m_known = false;
};

}  // namespace qhostty
