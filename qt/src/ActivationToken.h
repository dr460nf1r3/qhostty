#pragma once

class QString;

namespace qhostty {

// The compositor gives a window the focus only with a token of the program
// that the user clicked. Qt uses this one when it activates the next window.
// An empty token does nothing.
void setActivationToken(const QString& token);

}  // namespace qhostty
