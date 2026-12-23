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
  // The options of OpenSSH that have a value.
  const QString withValue = QStringLiteral("BDEFIJLOPQRSWbceilmopw");
  QString user;
  for (qsizetype index = 1; index < arguments.size(); ++index) {
    const QString& argument = arguments.at(index);
    if (argument == QStringLiteral("--")) {
      continue;
    }
    if (argument.size() < 2 || argument.front() != u'-') {
      QString host = argument;
      if (host.startsWith(QStringLiteral("ssh://"))) {
        return parse(host);
      }
      if (const qsizetype at = host.lastIndexOf(u'@'); at >= 0) {
        user = host.first(at);
        host = host.sliced(at + 1);
      }
      return isValidHost(host) ? std::optional(SshLink{user, host})
                               : std::nullopt;
    }
    // "-vp 22" and "-vp22" are both valid.
    for (qsizetype letter = 1; letter < argument.size(); ++letter) {
      if (withValue.contains(argument[letter])) {
        const bool isLast = letter + 1 == argument.size();
        if (argument[letter] == u'l') {
          user =
              isLast ? arguments.value(index + 1) : argument.sliced(letter + 1);
        }
        index += isLast ? 1 : 0;
        break;
      }
    }
  }
  return std::nullopt;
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

}  // namespace qhostty
