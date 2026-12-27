#include "Containers.h"

#include "ContainerRuntime.h"

#include <QProcess>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <numeric>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace qhostty {
namespace {

constexpr auto answerTimeout = 10s;

}  // namespace

QString Container::displayName() const {
  return runtime->displayName() + ": "_L1 + name;
}

TabColorRole Container::colorRole() const {
  QList<TabColorRole> roles = tabColorRoles();
  // It looks like an error.
  roles.removeOne(TabColorRole::Negative);
  if (roles.isEmpty()) {
    return TabColorRole::None;
  }
  // Not qHash, which can change between versions of Qt.
  constexpr unsigned factor = 31;
  const unsigned hash = std::accumulate(
      name.cbegin(), name.cend(), 0U, [](unsigned sum, QChar character) {
        return (sum * factor) + character.unicode();
      });
  return roles.at(static_cast<qsizetype>(hash % roles.size()));
}

QString Container::enterCommand(const ContainerShell& shell) const {
  return runtime->enterCommand(*this, shell);
}

QString Container::id() const {
  return runtime->id() + u'/' + (source == nullptr ? QString() : source->id()) +
         u'/' + name;
}

std::optional<Container> Container::fromId(const QString& id) {
  const QStringList parts = id.split(u'/');
  const auto find = [](const auto& runtimes, const QString& runtimeId) {
    const auto found =
        std::find_if(runtimes.cbegin(), runtimes.cend(),
                     [&runtimeId](const ContainerRuntime* candidate) {
                       return candidate->id() == runtimeId;
                     });
    return found == runtimes.cend() ? nullptr : *found;
  };
  if (parts.size() != 3 || !isContainerName(parts.at(2))) {
    return std::nullopt;
  }
  const ContainerRuntime* runtime = find(containerRuntimes(), parts.at(0));
  if (runtime == nullptr) {
    return std::nullopt;
  }
  return Container{parts.at(2), runtime, find(containerSources(), parts.at(1))};
}

ContainerList::ContainerList(QObject* parent) : QObject(parent) {}

bool ContainerList::isAvailable() {
  const QList<const ContainerSource*>& sources = containerSources();
  return std::any_of(
      sources.cbegin(), sources.cend(),
      [](const ContainerSource* source) { return source->isAvailable(); });
}

void ContainerList::refresh() {
  if (m_pending > 0) {
    return;
  }
  m_found.clear();
  // One more, so that a program that fails at once does not finish the list.
  m_pending = 1;
  for (const ContainerSource* source : containerSources()) {
    ask(*source);
  }
  finish({});
}

void ContainerList::ask(const ContainerSource& source) {
  if (!source.isAvailable()) {
    return;
  }
  ++m_pending;
  auto* process = new QProcess(this);
  process->setStandardErrorFile(QProcess::nullDevice());
  connect(process, &QProcess::finished, this, [this, process, &source] {
    finish(source.readList(process->readAllStandardOutput()));
    process->deleteLater();
  });
  connect(process, &QProcess::errorOccurred, this,
          [this, process](QProcess::ProcessError error) {
            // The other errors also end the process.
            if (error == QProcess::FailedToStart) {
              finish({});
              process->deleteLater();
            }
          });
  // The docker client waits for a daemon that does not answer.
  QTimer::singleShot(answerTimeout, process, &QProcess::kill);
  process->start(source.program(), source.listArguments());
}

void ContainerList::finish(const QList<Container>& found) {
  for (const Container& container : found) {
    // "docker" can be another name of podman.
    const bool isDuplicate = std::any_of(
        m_found.cbegin(), m_found.cend(), [&container](const Container& other) {
          return other.name == container.name &&
                 other.source->listArguments() ==
                     container.source->listArguments();
        });
    if (!isDuplicate) {
      m_found.append(container);
    }
  }
  if (--m_pending > 0) {
    return;
  }
  std::sort(m_found.begin(), m_found.end(),
            [](const Container& left, const Container& right) {
              return QString::localeAwareCompare(left.displayName(),
                                                 right.displayName()) < 0;
            });
  const bool isChanged = !m_known || m_containers != m_found;
  m_known = true;
  m_containers = m_found;
  if (isChanged) {
    emit changed();
  }
}

}  // namespace qhostty
