#include "settings/ConfigValues.h"

#include <QCoreApplication>
#include <QProcess>

namespace qhostty {

ConfigValues parseConfigValues(const QByteArray& text) {
  ConfigValues values;
  const QList<QByteArray> lines = text.split('\n');
  for (const QByteArray& rawLine : lines) {
    const QString line = QString::fromUtf8(rawLine);
    const qsizetype separator = line.indexOf(u'=');
    if (line.startsWith(u'#') || separator <= 0) {
      continue;
    }
    const QString key = line.left(separator).trimmed();
    const QString value = line.mid(separator + 1).trimmed();
    QStringList& list = values[key];
    // An empty value means unset. Repeatable keys print one empty line.
    if (!value.isEmpty()) {
      list.append(value);
    }
  }
  return values;
}

void runGhosttyCommand(const QStringList& arguments,
                       QObject* context,
                       std::function<void(std::optional<QByteArray>)> done) {
  // Not a child of the context: a child reports its end while the context is
  // already partly destroyed.
  auto* process = new QProcess();
  QObject::connect(context, &QObject::destroyed, process, [process] {
    process->kill();
    process->deleteLater();
  });
  QObject::connect(process, &QProcess::finished, context,
                   [process, done](int, QProcess::ExitStatus status) {
                     const QByteArray output = process->readAllStandardOutput();
                     process->deleteLater();
                     // Ghostty also prints values if the configuration has
                     // errors.
                     done(status == QProcess::NormalExit && !output.isEmpty()
                              ? std::optional(output)
                              : std::nullopt);
                   });
  QObject::connect(process, &QProcess::errorOccurred, context,
                   [process, done](QProcess::ProcessError error) {
                     // Other errors also end the process.
                     if (error == QProcess::FailedToStart) {
                       process->deleteLater();
                       done(std::nullopt);
                     }
                   });
  process->start(QCoreApplication::applicationFilePath(), arguments);
}

void loadConfigValues(ValueSource source,
                      QObject* context,
                      std::function<void(std::optional<ConfigValues>)> done) {
  QStringList arguments = {QStringLiteral("+show-config")};
  if (source == ValueSource::Defaults) {
    arguments.append(QStringLiteral("--default"));
  }
  runGhosttyCommand(
      arguments, context, [done](const std::optional<QByteArray>& output) {
        done(output ? std::optional(parseConfigValues(*output)) : std::nullopt);
      });
}

}  // namespace qhostty
