#pragma once

#include <QLockFile>
#include <QObject>
#include <QString>
#include <QStringList>

#include <chrono>
#include <cstdint>

class QLocalServer;
class QLocalSocket;

// Finds the running instance, and sends it the arguments of a later one.
class SingleInstance final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(SingleInstance)

 public:
  enum class StartResult : std::uint8_t {
    Primary,
    Forwarded,
    Failed,
  };
  Q_ENUM(StartResult)

  explicit SingleInstance(const QString& serverName, QObject* parent = nullptr);
  ~SingleInstance() override;

  // The running instance can be busy, for example while it opens a window.
  [[nodiscard]] StartResult start(
      const QStringList& arguments,
      const QString& workingDirectory,
      std::chrono::milliseconds timeout = std::chrono::seconds(5));
  [[nodiscard]] bool isPrimary() const { return m_primary; }
  [[nodiscard]] QString errorString() const { return m_error; }

 signals:
  void activationRequested(const QStringList& arguments,
                           const QString& workingDirectory);

 private:
  enum class ForwardResult : std::uint8_t {
    NoServer,
    Accepted,
    Failed,
  };

  [[nodiscard]] ForwardResult forward(const QStringList& arguments,
                                      const QString& workingDirectory,
                                      std::chrono::milliseconds timeout);
  // Sets the error.
  ForwardResult fail(const QString& error);
  void acceptConnections();
  void readSocket(QLocalSocket* socket);

  QString m_serverName;
  QLocalServer* m_server;
  QLockFile m_lock;
  QString m_error;
  bool m_primary = false;
};
