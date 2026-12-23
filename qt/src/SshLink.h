#pragma once

#include <QString>

#include <optional>

namespace qhostty {

// The target of an ssh:// link. Any web page can offer such a link, so only
// a user, host and port with harmless characters are valid.
struct SshLink {
  QString user;
  QString host;
  // Empty means the default port.
  std::optional<int> port = std::nullopt;

  [[nodiscard]] static bool isValidHost(const QString& host);
  [[nodiscard]] static std::optional<SshLink> parse(const QString& link);
  [[nodiscard]] QString displayName() const;
  // The shell command that connects.
  [[nodiscard]] QString command() const;
};

}  // namespace qhostty
