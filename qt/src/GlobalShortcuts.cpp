#include "GlobalShortcuts.h"

#include "GhosttyApp.h"
#include "PortalShortcuts.h"
#include "ShortcutTranslation.h"

#include <QAction>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QKeySequence>

#include <utility>

#ifdef QHOSTTY_HAS_GLOBAL_ACCEL
#include <KGlobalAccel>
#endif

namespace {

bool hasGlobalAccel() {
#ifdef QHOSTTY_HAS_GLOBAL_ACCEL
  const QDBusConnectionInterface* bus =
      QDBusConnection::sessionBus().interface();
  return bus != nullptr &&
         bus->isServiceRegistered(QStringLiteral("org.kde.kglobalaccel"));
#else
  return false;
#endif
}

#ifdef QHOSTTY_HAS_GLOBAL_ACCEL
// The same for the same keybind, so that KDE finds its settings again.
QString shortcutName(ghostty_input_trigger_s trigger, const QString& action) {
  constexpr qsizetype digestLength = 20;
  const uint32_t key = trigger.tag == GHOSTTY_TRIGGER_PHYSICAL
                           ? static_cast<uint32_t>(trigger.key.physical)
                           : trigger.key.unicode;
  const QString identity = QStringLiteral("%1:%2:%3:%4")
                               .arg(action)
                               .arg(static_cast<int>(trigger.tag))
                               .arg(static_cast<int>(trigger.mods))
                               .arg(key);
  const QByteArray digest =
      QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256);
  return QStringLiteral("ghostty-") +
         QString::fromLatin1(digest.toHex().left(digestLength));
}
#endif

}  // namespace

GlobalShortcuts::GlobalShortcuts(GhosttyApp* app, QObject* parent)
    : QObject(parent), m_app(app) {}

GlobalShortcuts::~GlobalShortcuts() {
  clear();
}

void GlobalShortcuts::refresh(ghostty_config_t config) {
  clear();
  if (config == nullptr ||
      qEnvironmentVariableIntValue("QHOSTTY_DISABLE_GLOBAL_SHORTCUTS") != 0) {
    return;
  }
  QList<Keybind> keybinds;
  ghostty_config_enumerate_global_keybinds(config, &keybinds,
                                           &GlobalShortcuts::collect);
  if (keybinds.isEmpty()) {
    return;
  }
  if (hasGlobalAccel()) {
    bindWithGlobalAccel(keybinds);
  } else {
    bindWithPortal(keybinds);
  }
}

bool GlobalShortcuts::collect(void* userdata,
                              ghostty_input_trigger_s trigger,
                              const char* action,
                              uintptr_t actionLength) {
  if (actionLength > 0) {
    static_cast<QList<Keybind>*>(userdata)->append(
        {trigger,
         QString::fromUtf8(action, static_cast<qsizetype>(actionLength))});
  }
  return true;
}

void GlobalShortcuts::bindWithPortal(const QList<Keybind>& keybinds) {
  QHash<QString, QString> actions;
  for (const Keybind& keybind : keybinds) {
    const QString trigger = qhostty::portalTrigger(keybind.trigger);
    if (!trigger.isEmpty()) {
      actions.insert(trigger, keybind.action);
    }
  }
  if (actions.isEmpty()) {
    return;
  }
  m_portal = new qhostty::PortalShortcuts(actions, this);
  connect(m_portal, &qhostty::PortalShortcuts::activated, m_app,
          &GhosttyApp::performBindingAction);
}

void GlobalShortcuts::bindWithGlobalAccel(const QList<Keybind>& keybinds) {
#ifdef QHOSTTY_HAS_GLOBAL_ACCEL
  KGlobalAccel* globalAccel = KGlobalAccel::self();
  for (const Keybind& keybind : keybinds) {
    const QKeySequence sequence = qhostty::shortcutForTrigger(keybind.trigger);
    if (sequence.isEmpty()) {
      continue;
    }
    auto* action = new QAction(keybind.action, this);
    action->setObjectName(shortcutName(keybind.trigger, keybind.action));
    connect(action, &QAction::triggered, m_app,
            [app = m_app, text = keybind.action] {
              app->performBindingAction(text);
            });
    m_actions.append(action);
    globalAccel->setDefaultShortcut(action, {sequence},
                                    KGlobalAccel::NoAutoloading);
    globalAccel->setShortcut(action, {sequence}, KGlobalAccel::NoAutoloading);
  }
#else
  Q_UNUSED(keybinds);
#endif
}

void GlobalShortcuts::clear() {
  if (m_portal != nullptr) {
    // It lives until the portal has replied.
    m_portal->close();
    m_portal = nullptr;
  }
  for (QAction* action : std::as_const(m_actions)) {
#ifdef QHOSTTY_HAS_GLOBAL_ACCEL
    KGlobalAccel::self()->removeAllShortcuts(action);
#endif
    delete action;
  }
  m_actions.clear();
}
