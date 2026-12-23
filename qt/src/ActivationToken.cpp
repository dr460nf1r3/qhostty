#include "ActivationToken.h"

#include <QString>
#include <QtEnvironmentVariables>

namespace qhostty {

void setActivationToken(const QString& token) {
  if (!token.isEmpty()) {
    qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
  }
}

}  // namespace qhostty
