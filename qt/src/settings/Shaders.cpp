#include "settings/Shaders.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>

#include <chrono>
#include <utility>

namespace qhostty {

namespace {
using namespace std::chrono_literals;

constexpr std::chrono::milliseconds transferTimeout = 15s;
// The largest shader has less than 30 kilobytes.
constexpr qint64 largestShader = 1024 * 1024;
}  // namespace

ShaderCollection ShaderCollection::bundled() {
  ShaderCollection result;
  QFile file(QStringLiteral(":/settings/shaders.json"));
  if (!file.open(QIODevice::ReadOnly)) {
    return result;
  }
  const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
  if (!document.isObject()) {
    return result;
  }
  const QJsonObject root = document.object();
  result.repository = QUrl(root.value(QStringLiteral("repository")).toString());
  result.source = QUrl(root.value(QStringLiteral("source")).toString());
  const QJsonArray shaders = root.value(QStringLiteral("shaders")).toArray();
  for (const QJsonValue& value : shaders) {
    const QJsonObject shader = value.toObject();
    result.shaders.append(
        {shader.value(QStringLiteral("name")).toString(),
         shader.value(QStringLiteral("file")).toString(),
         QByteArray::fromHex(
             shader.value(QStringLiteral("sha256")).toString().toLatin1())});
  }
  return result;
}

QString shaderPath(const Shader& shader) {
  return QStandardPaths::writableLocation(
             QStandardPaths::GenericConfigLocation) +
         QStringLiteral("/ghostty/shaders/") + shader.name +
         QStringLiteral(".glsl");
}

ShaderDownload::ShaderDownload(const QUrl& source,
                               QByteArray sha256,
                               QString path,
                               QObject* parent)
    : QObject(parent),
      m_sha256(std::move(sha256)),
      m_path(std::move(path)),
      m_network(new QNetworkAccessManager(this)) {
  QNetworkRequest request(source);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("Qhostty"));
  request.setTransferTimeout(static_cast<int>(transferTimeout.count()));
  QNetworkReply* reply = m_network->get(request);
  connect(reply, &QNetworkReply::downloadProgress, reply,
          [reply](qint64 received) {
            if (received > largestShader) {
              reply->abort();
            }
          });
  connect(reply, &QNetworkReply::finished, this,
          [this, reply] { save(reply); });
}

void ShaderDownload::save(QNetworkReply* reply) {
  reply->deleteLater();
  if (reply->error() != QNetworkReply::NoError) {
    emit failed(reply->errorString());
    return;
  }
  const QByteArray content = reply->readAll();
  if (QCryptographicHash::hash(content, QCryptographicHash::Sha256) !=
      m_sha256) {
    emit failed(tr("The checksum is wrong."));
    return;
  }
  const QString directory = QFileInfo(m_path).path();
  if (!QDir().mkpath(directory)) {
    emit failed(tr("Could not create the folder %1.").arg(directory));
    return;
  }
  QSaveFile file(m_path);
  if (!file.open(QIODevice::WriteOnly) ||
      file.write(content) != content.size() || !file.commit()) {
    emit failed(file.errorString());
    return;
  }
  emit finished();
}

}  // namespace qhostty
