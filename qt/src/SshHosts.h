#pragma once

#include <QString>
#include <QStringList>

namespace qhostty {

// The host names in an OpenSSH client configuration and its includes, in
// their order. Patterns are left out.
[[nodiscard]] QStringList sshHosts(const QString& configPath);
// The hosts of the user.
[[nodiscard]] QStringList sshHosts();

}  // namespace qhostty
