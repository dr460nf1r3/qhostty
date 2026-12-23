#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include <cstdint>

#include <ghostty_ext.h>

class GhosttyApp;
class QAction;

namespace qhostty {
class PortalShortcuts;
}

// The keybinds with the "global:" prefix. KGlobalAccel only works where the
// KDE daemon runs. Everywhere else, and in builds without KDE Frameworks,
// this uses the XDG portal like GTK Ghostty.
class GlobalShortcuts final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(GlobalShortcuts)

 public:
  explicit GlobalShortcuts(GhosttyApp* app, QObject* parent = nullptr);
  ~GlobalShortcuts() override;

  void refresh(ghostty_config_t config);

 private:
  struct Keybind {
    ghostty_input_trigger_s trigger = {};
    QString action;
  };

  // A ghostty_config_enumerate_global_keybinds callback for QList<Keybind>.
  static bool collect(void* userdata,
                      ghostty_input_trigger_s trigger,
                      const char* action,
                      uintptr_t actionLength);
  void bindWithPortal(const QList<Keybind>& keybinds);
  void bindWithGlobalAccel(const QList<Keybind>& keybinds);
  void clear();

  GhosttyApp* m_app;
  // Shortcuts of KGlobalAccel.
  QList<QAction*> m_actions;
  qhostty::PortalShortcuts* m_portal = nullptr;
};
