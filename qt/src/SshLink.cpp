#include "SshLink.h"

#include "DropText.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

namespace qhostty {

bool SshLink::isValidHost(const QString& host) {
  // A leading "-" would be an option of ssh.
  static const QRegularExpression valid(
      QStringLiteral(R"(\A[A-Za-z0-9:][A-Za-z0-9.:_-]*\z)"));
  return valid.match(host).hasMatch();
}

std::optional<SshLink> SshLink::parse(const QString& link) {
  // A leading "-" would be an option of ssh.
  static const QRegularExpression validUser(
      QStringLiteral(R"(\A[A-Za-z0-9_][A-Za-z0-9._-]*\z)"));

  const QUrl url(link, QUrl::StrictMode);
  const QString user = url.userName();
  const QString host = url.host(QUrl::EncodeUnicode);
  if (!url.isValid() || url.scheme() != QStringLiteral("ssh") ||
      !isValidHost(host) ||
      (!user.isEmpty() && !validUser.match(user).hasMatch())) {
    return std::nullopt;
  }
  SshLink result = {user, host};
  if (url.port() > 0) {
    result.port = url.port();
  }
  return result;
}

QString SshLink::displayName() const {
  QString name = user.isEmpty() ? host : user + u'@' + host;
  if (port) {
    name += QStringLiteral(" (%1)").arg(*port);
  }
  return name;
}

std::optional<SshLink> SshLink::fromArguments(const QStringList& arguments) {
  if (arguments.isEmpty() ||
      QFileInfo(arguments.constFirst()).fileName() != QStringLiteral("ssh")) {
    return std::nullopt;
  }
  constexpr QLatin1StringView withValue("BDEFIJLOPQRSWbceilmopw");
  CommandOptions options = readOptions(arguments, 1, withValue);
  // ssh also reads options after the host.
  options.options +=
      readOptions(arguments, options.operand + 1, withValue).options;
  const QString target = arguments.value(options.operand);

  std::optional<SshLink> link = std::nullopt;
  if (target.startsWith(QStringLiteral("ssh://"))) {
    link = parse(target);
  } else {
    const qsizetype at = target.lastIndexOf(u'@');
    link = {at < 0 ? options.value(u"l") : target.first(at),
            target.sliced(at + 1)};
  }
  if (!link || !isValidHost(link->host)) {
    return std::nullopt;
  }
  bool isNumber = false;
  if (const int port = options.value(u"p").toInt(&isNumber);
      isNumber && !link->port) {
    link->port = port;
  }
  for (const CommandOption& option : options.options) {
    // They mean the same for ssh and scp.
    if (option.name.size() == 1 &&
        QStringLiteral("46CFJScio").contains(option.name)) {
      link->options.append(option);
    }
  }
  return link;
}

QString SshLink::command(const QString& directory) const {
  QStringList arguments = {QStringLiteral("ssh")};
  if (port) {
    arguments << QStringLiteral("-p") << QString::number(*port);
  }
  if (!user.isEmpty()) {
    arguments << QStringLiteral("-l") << user;
  }
  if (!directory.isEmpty()) {
    // ssh gives a command no terminal without this.
    arguments << QStringLiteral("-t");
  }
  arguments << QStringLiteral("--") << host;
  if (!directory.isEmpty()) {
    // The shell on this computer and the one on the server read the quotes.
    arguments << ghosttyShellQuote(QStringLiteral("cd ") +
                                   ghosttyShellQuote(directory) +
                                   QStringLiteral(" && exec \"$SHELL\" -l"));
  }
  return arguments.join(u' ');
}

QString SshLink::copyCommand(const QStringList& files,
                             const QString& directory) const {
  QStringList arguments = {QStringLiteral("scp"), QStringLiteral("-r")};
  if (port) {
    arguments << QStringLiteral("-P") << QString::number(*port);
  }
  for (const CommandOption& option : options) {
    arguments << u'-' + option.name;
    if (!option.value.isEmpty()) {
      arguments << ghosttyShellQuote(option.value);
    }
  }
  arguments << QStringLiteral("--");
  for (const QString& file : files) {
    arguments << ghosttyShellQuote(file);
  }
  QString target = host.contains(u':') ? u'[' + host + u']' : host;
  if (!user.isEmpty()) {
    target.prepend(user + u'@');
  }
  // Without a folder, scp uses the home folder.
  QString folder = directory;
  if (folder == u"~") {
    folder.clear();
  } else if (folder.startsWith(QStringLiteral("~/"))) {
    folder = folder.sliced(2);
  }
  if (!folder.isEmpty() && !folder.endsWith(u'/')) {
    // Else scp makes a file with this name if there is no such folder.
    folder += u'/';
  }
  arguments << ghosttyShellQuote(target + u':' + folder);
  return arguments.join(u' ');
}

}  // namespace qhostty
