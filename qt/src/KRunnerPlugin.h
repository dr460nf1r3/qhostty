#pragma once

#include <QDBusArgument>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>

class GhosttyApp;

namespace qhostty {

// A result in KRunner, (sssida{sv}) on D-Bus.
struct RunnerMatch {
  QString id;
  QString text;
  QString iconName;
  int categoryRelevance = 0;
  double relevance = 0;
  QVariantMap properties;
};

// An extra button of a result, (sss) on D-Bus. Qhostty has none.
struct RunnerAction {
  QString id;
  QString text;
  QString iconName;
};

QDBusArgument& operator<<(QDBusArgument& argument, const RunnerMatch& match);
const QDBusArgument& operator>>(const QDBusArgument& argument,
                                RunnerMatch& match);
QDBusArgument& operator<<(QDBusArgument& argument, const RunnerAction& action);
const QDBusArgument& operator>>(const QDBusArgument& argument,
                                RunnerAction& action);

// Finds open tabs, presets and SSH hosts in KRunner, through org.kde.krunner1.
class KRunnerPlugin final : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.krunner1")

 public:
  explicit KRunnerPlugin(GhosttyApp* app);

  bool registerOnSessionBus();

 public slots:
  Q_SCRIPTABLE QList<qhostty::RunnerAction> Actions();
  Q_SCRIPTABLE QList<qhostty::RunnerMatch> Match(const QString& query);
  Q_SCRIPTABLE void SetActivationToken(const QString& token);
  Q_SCRIPTABLE void Run(const QString& matchId, const QString& actionId);
  Q_SCRIPTABLE void Teardown();

 private:
  GhosttyApp* m_app;
};

}  // namespace qhostty

Q_DECLARE_METATYPE(qhostty::RunnerMatch)
Q_DECLARE_METATYPE(qhostty::RunnerAction)
