#include "Containers.h"

#include "ContainerRuntime.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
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

enum Field : int {
  NameField,
  StateField,
  LabelsField,
  FieldCount,
};

QStringList listArguments() {
  return {u"ps"_s, u"--all"_s, u"--format"_s,
          u"{{.Names}}\t{{.State}}\t{{.Labels}}"_s};
}

// The name is a part of shell commands.
bool isValidName(const QString& name) {
  static const QRegularExpression valid(
      QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9_.-]*\z)"));
  return valid.match(name).hasMatch();
}

// Podman before 5 prints a map of Go, and Docker a list with commas.
QStringList readLabels(QString text) {
  constexpr QLatin1StringView mapStart("map[");
  if (!text.startsWith(mapStart)) {
    return text.split(u',');
  }
  text = text.sliced(mapStart.size()).chopped(1);
  return text.replace(u':', u'=').split(u' ');
}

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

QList<ListedContainer> readContainers(const QByteArray& output,
                                      const ContainerEngine& engine) {
  QList<ListedContainer> containers;
  const QStringList lines =
      QString::fromUtf8(output).split(u'\n', Qt::SkipEmptyParts);
  for (const QString& line : lines) {
    const QStringList fields = line.split(u'\t');
    if (fields.size() < FieldCount || !isValidName(fields.at(NameField))) {
      continue;
    }
    const QStringList labels = readLabels(fields.at(LabelsField));
    const QList<const ContainerRuntime*>& runtimes = containerRuntimes();
    const auto owner = std::find_if(runtimes.cbegin(), runtimes.cend(),
                                    [&](const ContainerRuntime* runtime) {
                                      return runtime->isOwner(labels, engine);
                                    });
    if (owner == runtimes.cend() || (!(*owner)->startsContainers() &&
                                     fields.at(StateField) != "running"_L1)) {
      continue;
    }
    const QString& name = fields.at(NameField);
    containers.append({{name, *owner}, (*owner)->enterCommand(name, engine)});
  }
  return containers;
}

ContainerList::ContainerList(QObject* parent) : QObject(parent) {}

bool ContainerList::isAvailable() {
  const QList<const ContainerEngine*>& engines = containerEngines();
  return std::any_of(
      engines.cbegin(), engines.cend(), [](const ContainerEngine* engine) {
        return !QStandardPaths::findExecutable(engine->program()).isEmpty();
      });
}

void ContainerList::refresh() {
  if (m_pending > 0) {
    return;
  }
  m_found.clear();
  // One more, so that an engine that fails at once does not finish the list.
  m_pending = 1;
  for (const ContainerEngine* engine : containerEngines()) {
    ask(*engine);
  }
  finish({});
}

void ContainerList::ask(const ContainerEngine& engine) {
  const QString program = QStandardPaths::findExecutable(engine.program());
  if (program.isEmpty()) {
    return;
  }
  ++m_pending;
  auto* process = new QProcess(this);
  process->setStandardErrorFile(QProcess::nullDevice());
  connect(process, &QProcess::finished, this, [this, process, &engine] {
    finish(readContainers(process->readAllStandardOutput(), engine));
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
  process->start(program, listArguments());
}

void ContainerList::finish(const QList<ListedContainer>& found) {
  for (const ListedContainer& container : found) {
    // "docker" can be another name of podman.
    const bool isDuplicate =
        std::any_of(m_found.cbegin(), m_found.cend(),
                    [&container](const ListedContainer& other) {
                      return other.container.name == container.container.name;
                    });
    if (!isDuplicate) {
      m_found.append(container);
    }
  }
  if (--m_pending > 0) {
    return;
  }
  std::sort(m_found.begin(), m_found.end(),
            [](const ListedContainer& left, const ListedContainer& right) {
              return QString::localeAwareCompare(
                         left.container.displayName(),
                         right.container.displayName()) < 0;
            });
  const bool isChanged = !m_known || m_containers != m_found;
  m_known = true;
  m_containers = m_found;
  if (isChanged) {
    emit changed();
  }
}

}  // namespace qhostty
