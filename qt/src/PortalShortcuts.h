#pragma once

#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QDBusMessage;

namespace qhostty {

// A session of the XDG GlobalShortcuts portal. The portal binds the
// shortcuts of a session only once, so each configuration needs its own.
class PortalShortcuts final : public QObject {
  Q_OBJECT

 public:
  // The actions by trigger, see portalTrigger.
  explicit PortalShortcuts(QHash<QString, QString> actions,
                           QObject* parent = nullptr);

  // Also deletes the object, when the portal knows the session.
  void close();

 signals:
  void activated(const QString& action);

 private slots:
  void onSessionCreated(uint response, const QVariantMap& results);
  void onShortcutsBound(uint response, const QVariantMap& results);
  void onActivated(const QDBusObjectPath& session,
                   const QString& id,
                   qulonglong timestamp,
                   const QVariantMap& options);

 private:
  // Returns the token for a request whose response goes to the slot.
  [[nodiscard]] QString prepareRequest(const char* slot);
  void send(const QDBusMessage& message);
  void createSession();
  void bindShortcuts();
  void closeSession();

  QHash<QString, QString> m_actions;
  QString m_session;
  bool m_creating = false;
  bool m_closing = false;
};

}  // namespace qhostty
