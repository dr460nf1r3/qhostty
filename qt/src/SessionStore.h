#pragma once

#include <QJsonArray>
#include <QString>

#include <cstdint>

#include <ghostty.h>

namespace qhostty {

// The windows of the last session, for window-save-state.
class SessionStore final {
 public:
  enum class Mode : std::uint8_t {
    // Save when the desktop session ends, and restore once.
    Default,
    Never,
    // Save each time the last window closes.
    Always,
  };

  // Without an app ID, nothing is saved or restored.
  explicit SessionStore(const QString& appId);

  [[nodiscard]] static Mode mode(ghostty_config_t config);
  // True while the desktop logs out. Plasma on Wayland does not use the
  // session manager of Qt, but owns a D-Bus name during the logout.
  [[nodiscard]] static bool desktopSessionEnds();

  void save(const QJsonArray& windows) const;
  // Also removes the saved windows, so that they come back only once.
  [[nodiscard]] QJsonArray take() const;
  void remove() const;

 private:
  QString m_path;
};

}  // namespace qhostty
