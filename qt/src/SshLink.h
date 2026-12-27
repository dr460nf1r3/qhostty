#pragma once

#include "CommandOptions.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace qhostty {

// The target of an ssh:// link. Any web page can offer such a link, so only
// a user, host and port with harmless characters are valid.
struct SshLink {
  QString user;
  QString host;
  // Empty means the default port.
  std::optional<int> port = std::nullopt;
  // The options of a running ssh that scp also has.
  QList<CommandOption> options = {};

  [[nodiscard]] static bool isValidHost(const QString& host);
  [[nodiscard]] static std::optional<SshLink> parse(const QString& link);
  [[nodiscard]] QString displayName() const;
  // The shell command that connects, and optionally opens a folder there.
  [[nodiscard]] QString command(const QString& directory = {}) const;
  // The shell command that copies files and folders to a folder there.
  [[nodiscard]] QString copyCommand(const QStringList& files,
                                    const QString& directory) const;
  // The target in the command line of a running ssh.
  [[nodiscard]] static std::optional<SshLink> fromArguments(
      const QStringList& arguments);
};

}  // namespace qhostty
