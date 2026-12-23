#include "SshLink.h"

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

QString SshLink::command() const {
  QStringList arguments = {QStringLiteral("ssh")};
  if (port) {
    arguments << QStringLiteral("-p") << QString::number(*port);
  }
  if (!user.isEmpty()) {
    arguments << QStringLiteral("-l") << user;
  }
  arguments << QStringLiteral("--") << host;
  return arguments.join(u' ');
}

}  // namespace qhostty
