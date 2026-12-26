#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

namespace qhostty {

struct Shader {
  QString name;
  // Relative to the source of the collection.
  QString file;
  QByteArray sha256;
};

// The shaders to choose from. They are not part of Qhostty, because many of
// them have no license or a non-commercial one.
struct ShaderCollection {
  // The web page.
  QUrl repository;
  QUrl source;
  QList<Shader> shaders;

  // The list in the resources of Qhostty.
  [[nodiscard]] static ShaderCollection bundled();
};

// Where a shader of the collection is stored. Ghostty can use it there, too.
[[nodiscard]] QString shaderPath(const Shader& shader);

// Downloads a shader. A file with the wrong checksum is not saved.
class ShaderDownload final : public QObject {
  Q_OBJECT

 public:
  ShaderDownload(const QUrl& source,
                 QByteArray sha256,
                 QString path,
                 QObject* parent = nullptr);

 signals:
  void finished();
  void failed(const QString& error);

 private:
  void save(QNetworkReply* reply);

  const QByteArray m_sha256;
  const QString m_path;
  QNetworkAccessManager* m_network;
};

}  // namespace qhostty
