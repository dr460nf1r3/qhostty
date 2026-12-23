#include "KRunnerPlugin.h"

#include "ActivationToken.h"
#include "ActivityTracker.h"
#include "GhosttyApp.h"
#include "MainWindow.h"
#include "Presets.h"
#include "SshHosts.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QDBusConnection>
#include <QDBusMetaType>
#include <QGuiApplication>
#include <QStringList>

#include <algorithm>

namespace qhostty {
namespace {

const QString objectPath = QStringLiteral("/runner");
const QString tabPrefix = QStringLiteral("tab:");
const QString presetPrefix = QStringLiteral("preset:");
const QString sshPrefix = QStringLiteral("ssh:");

// "Moderate" in KRunner, so applications stay above the tabs.
constexpr int categoryRelevance = 50;
constexpr qsizetype minimumQueryLength = 3;
constexpr double titleRelevance = 0.8;
constexpr double detailRelevance = 0.5;
constexpr double otherActivityFactor = 0.5;

bool containsAll(const QString& text, const QStringList& words) {
  return std::all_of(words.cbegin(), words.cend(),
                     [&text](const QString& word) {
                       return text.contains(word, Qt::CaseInsensitive);
                     });
}

QString tabId(const TerminalTab* tab) {
  return tabPrefix + QString::number(reinterpret_cast<quintptr>(tab));
}

}  // namespace

QDBusArgument& operator<<(QDBusArgument& argument, const RunnerMatch& match) {
  argument.beginStructure();
  argument << match.id << match.text << match.iconName
           << match.categoryRelevance << match.relevance << match.properties;
  argument.endStructure();
  return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument,
                                RunnerMatch& match) {
  argument.beginStructure();
  argument >> match.id >> match.text >> match.iconName >>
      match.categoryRelevance >> match.relevance >> match.properties;
  argument.endStructure();
  return argument;
}

QDBusArgument& operator<<(QDBusArgument& argument, const RunnerAction& action) {
  argument.beginStructure();
  argument << action.id << action.text << action.iconName;
  argument.endStructure();
  return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument,
                                RunnerAction& action) {
  argument.beginStructure();
  argument >> action.id >> action.text >> action.iconName;
  argument.endStructure();
  return argument;
}

KRunnerPlugin::KRunnerPlugin(GhosttyApp* app) : QObject(app), m_app(app) {
  qDBusRegisterMetaType<RunnerMatch>();
  qDBusRegisterMetaType<QList<RunnerMatch>>();
  qDBusRegisterMetaType<RunnerAction>();
  qDBusRegisterMetaType<QList<RunnerAction>>();
}

bool KRunnerPlugin::registerOnSessionBus() {
  return QDBusConnection::sessionBus().registerObject(
      objectPath, this, QDBusConnection::ExportScriptableSlots);
}

QList<RunnerAction> KRunnerPlugin::Actions() {
  return {};
}

QList<RunnerMatch> KRunnerPlugin::Match(const QString& query) {
  const QString text = query.trimmed();
  if (text.size() < minimumQueryLength) {
    return {};
  }
  const QStringList words = text.split(u' ', Qt::SkipEmptyParts);
  const auto makeMatch = [&words](const QString& id, const QString& title,
                                  const QString& detail,
                                  const QString& category) {
    return RunnerMatch{
        .id = id,
        .text = title,
        .iconName = QStringLiteral("io.github.dr460nf1r3.qhostty"),
        .categoryRelevance = categoryRelevance,
        .relevance =
            containsAll(title, words) ? titleRelevance : detailRelevance,
        .properties = {{QStringLiteral("category"), category},
                       {QStringLiteral("subtext"), detail}},
    };
  };

  QList<RunnerMatch> matches;
  for (const MainWindow* window : m_app->windows()) {
    if (window->isQuickTerminal()) {
      continue;
    }
    for (const TerminalTab* tab : window->tabs()) {
      const TerminalWidget* terminal = tab->activeTerminal();
      const QString directory =
          terminal == nullptr ? QString() : terminal->currentDirectory();
      if (containsAll(tab->title() + u' ' + directory, words)) {
        RunnerMatch match =
            makeMatch(tabId(tab), tab->title(), directory, tr("Terminal Tabs"));
        if (!m_app->activities()->isInCurrentActivity(window)) {
          match.relevance *= otherActivityFactor;
        }
        matches.append(match);
      }
    }
  }
  for (const Preset& preset : loadPresets()) {
    if (containsAll(preset.name + u' ' + preset.command, words)) {
      matches.append(makeMatch(presetPrefix + preset.name, preset.name,
                               preset.command, tr("Terminal Presets")));
    }
  }
  for (const QString& host : sshHosts()) {
    if (containsAll(QStringLiteral("ssh ") + host, words)) {
      matches.append(makeMatch(sshPrefix + host, host, sshPreset(host).command,
                               tr("SSH Hosts")));
    }
  }
  return matches;
}

void KRunnerPlugin::SetActivationToken(const QString& token) {
  setActivationToken(token);
}

void KRunnerPlugin::Run(const QString& matchId, const QString&) {
  for (const MainWindow* window : m_app->windows()) {
    for (const TerminalTab* tab : window->tabs()) {
      // The tab can be gone since the search.
      if (tabId(tab) == matchId && tab->activeTerminal() != nullptr) {
        tab->activeTerminal()->present();
        return;
      }
    }
  }
  for (const Preset& preset : loadPresets()) {
    if (presetPrefix + preset.name == matchId) {
      openPreset(m_app, preset);
      return;
    }
  }
  // Any program can send a match, so the host must be in the list.
  for (const QString& host : sshHosts()) {
    if (sshPrefix + host == matchId) {
      openPreset(m_app, sshPreset(host));
      return;
    }
  }
}

void KRunnerPlugin::Teardown() {}

}  // namespace qhostty
