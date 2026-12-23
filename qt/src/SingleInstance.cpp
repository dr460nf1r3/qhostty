#include "SingleInstance.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUuid>

#include <optional>

#if defined(Q_OS_LINUX)
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

constexpr int protocolVersion = 1;
constexpr qsizetype maximumPayloadSize = 1024 * 1024;
constexpr qsizetype maximumArguments = 4096;

const QString versionKey = QStringLiteral("version");
const QString requestIdKey = QStringLiteral("requestId");
const QString argumentsKey = QStringLiteral("arguments");
const QString workingDirectoryKey = QStringLiteral("workingDirectory");
const QString statusKey = QStringLiteral("status");
const QString acceptedStatus = QStringLiteral("accepted");
const QString rejectedStatus = QStringLiteral("rejected");

struct Request {
  QString id;
  QStringList arguments;
  QString workingDirectory;
};

QByteArray toLine(const QJsonObject& message) {
  return QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
}

// Nothing if the line is not a message of this protocol version.
std::optional<QJsonObject> fromLine(const QByteArray& line) {
  QJsonParseError error;
  const QJsonDocument document = QJsonDocument::fromJson(line, &error);
  const QJsonObject message = document.object();
  if (error.error != QJsonParseError::NoError ||
      message.value(versionKey).toInt() != protocolVersion) {
    return std::nullopt;
  }
  return message;
}

std::optional<Request> parseRequest(const QByteArray& line) {
  const std::optional<QJsonObject> message = fromLine(line);
  if (!message) {
    return std::nullopt;
  }
  const QJsonArray arguments = message->value(argumentsKey).toArray();
  Request request;
  request.id = message->value(requestIdKey).toString();
  request.workingDirectory = message->value(workingDirectoryKey).toString();
  if (request.id.isEmpty() || request.workingDirectory.isEmpty() ||
      arguments.size() > maximumArguments) {
    return std::nullopt;
  }
  for (const QJsonValue& argument : arguments) {
    if (!argument.isString()) {
      return std::nullopt;
    }
    request.arguments.append(argument.toString());
  }
  return request;
}

bool isAccepted(const QByteArray& line, const QString& requestId) {
  const std::optional<QJsonObject> reply = fromLine(line);
  return reply && reply->value(requestIdKey).toString() == requestId &&
         reply->value(statusKey).toString() == acceptedStatus;
}

// True if the other process runs as the same user.
bool isTrusted(const QLocalSocket& socket) {
#if defined(Q_OS_LINUX)
  ucred credentials = {};
  socklen_t length = sizeof(credentials);
  const int descriptor = static_cast<int>(socket.socketDescriptor());
  return descriptor >= 0 &&
         getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &credentials,
                    &length) == 0 &&
         credentials.uid == geteuid();
#else
  Q_UNUSED(socket);
  return true;
#endif
}

}  // namespace

SingleInstance::SingleInstance(const QString& serverName, QObject* parent)
    : QObject(parent),
      m_serverName(QDir::temp().absoluteFilePath(serverName)),
      m_server(new QLocalServer(this)),
      m_lock(m_serverName + QStringLiteral(".lock")) {
  m_lock.setStaleLockTime(0);
  m_server->setSocketOptions(QLocalServer::UserAccessOption);
  connect(m_server, &QLocalServer::newConnection, this,
          &SingleInstance::acceptConnections);
}

SingleInstance::~SingleInstance() {
  if (m_primary) {
    m_server->close();
    QLocalServer::removeServer(m_serverName);
  }
}

SingleInstance::StartResult SingleInstance::start(
    const QStringList& arguments,
    const QString& workingDirectory,
    std::chrono::milliseconds timeout) {
  // Try the running instance first: listening can remove its socket.
  switch (forward(arguments, workingDirectory, timeout)) {
    case ForwardResult::Accepted:
      return StartResult::Forwarded;
    case ForwardResult::Failed:
      return StartResult::Failed;
    case ForwardResult::NoServer:
      break;
  }

  if (!m_lock.tryLock(static_cast<int>(timeout.count()))) {
    // Another process has the lock, and possibly listens only now.
    switch (forward(arguments, workingDirectory, timeout)) {
      case ForwardResult::Accepted:
        return StartResult::Forwarded;
      case ForwardResult::NoServer:
        m_error = QStringLiteral("Another Qhostty instance is starting");
        return StartResult::Failed;
      case ForwardResult::Failed:
        return StartResult::Failed;
    }
  }

  // With the lock, no other instance uses the socket. A process that crashed
  // can leave the file.
  QLocalServer::removeServer(m_serverName);
  if (!m_server->listen(m_serverName)) {
    m_error = m_server->errorString();
    m_lock.unlock();
    return StartResult::Failed;
  }
  m_primary = true;
  m_error.clear();
  return StartResult::Primary;
}

SingleInstance::ForwardResult SingleInstance::fail(const QString& error) {
  m_error = error;
  return ForwardResult::Failed;
}

SingleInstance::ForwardResult SingleInstance::forward(
    const QStringList& arguments,
    const QString& workingDirectory,
    std::chrono::milliseconds timeout) {
  const int wait = static_cast<int>(timeout.count());
  QLocalSocket socket;
  socket.connectToServer(m_serverName, QIODevice::ReadWrite);
  if (!socket.waitForConnected(wait)) {
    const bool noServer =
        socket.error() == QLocalSocket::ServerNotFoundError ||
        socket.error() == QLocalSocket::ConnectionRefusedError;
    return noServer ? ForwardResult::NoServer : fail(socket.errorString());
  }

  const QString requestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  const QByteArray request = toLine({
      {versionKey, protocolVersion},
      {requestIdKey, requestId},
      {argumentsKey, QJsonArray::fromStringList(arguments)},
      {workingDirectoryKey, QDir(workingDirectory).absolutePath()},
  });
  if (request.size() > maximumPayloadSize) {
    return fail(QStringLiteral("The arguments are too long"));
  }
  if (socket.write(request) != request.size()) {
    return fail(socket.errorString());
  }
  while (socket.bytesToWrite() > 0) {
    if (!socket.waitForBytesWritten(wait)) {
      return fail(socket.errorString());
    }
  }
  while (!socket.canReadLine()) {
    if (!socket.waitForReadyRead(wait)) {
      return fail(QStringLiteral("The running Qhostty does not reply"));
    }
  }
  if (!isAccepted(socket.readLine(), requestId)) {
    return fail(QStringLiteral("The running Qhostty rejected the request"));
  }
  m_error.clear();
  return ForwardResult::Accepted;
}

void SingleInstance::acceptConnections() {
  while (QLocalSocket* socket = m_server->nextPendingConnection()) {
    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    if (!isTrusted(*socket)) {
      socket->abort();
      socket->deleteLater();
      continue;
    }
    connect(socket, &QLocalSocket::readyRead, this,
            [this, socket] { readSocket(socket); });
    readSocket(socket);
  }
}

void SingleInstance::readSocket(QLocalSocket* socket) {
  if (socket->bytesAvailable() > maximumPayloadSize) {
    socket->abort();
    return;
  }
  if (!socket->canReadLine()) {
    return;
  }
  const std::optional<Request> request = parseRequest(socket->readLine());
  // Reply before the activation: it opens a window, and can take longer than
  // the other process waits.
  socket->write(toLine({
      {versionKey, protocolVersion},
      {requestIdKey, request ? request->id : QString()},
      {statusKey, request ? acceptedStatus : rejectedStatus},
  }));
  socket->flush();
  socket->disconnectFromServer();
  if (request) {
    emit activationRequested(request->arguments, request->workingDirectory);
  }
}
