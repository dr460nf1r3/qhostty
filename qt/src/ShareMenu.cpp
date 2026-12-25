#include "ShareMenu.h"

#if defined(QHOSTTY_HAS_PURPOSE)
#include <Purpose/AlternativesModel>
#include <Purpose/Menu>

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QTemporaryDir>
#include <QUrl>
#endif

namespace qhostty {

#if defined(QHOSTTY_HAS_PURPOSE)
namespace {

bool isWebAddress(const QString& text) {
  const QUrl url(text, QUrl::StrictMode);
  return url.isValid() && !url.host().isEmpty() &&
         (url.scheme() == QStringLiteral("https") ||
          url.scheme() == QStringLiteral("http"));
}

// Purpose shares only files. The programs can read the file after the menu
// is gone, so it stays until Qhostty ends.
QString writeSharedText(const QString& text) {
  static const QTemporaryDir directory;
  static int number = 0;
  QFile file(directory.filePath(
      QCoreApplication::translate("ShareMenu", "Terminal text %1.txt")
          .arg(++number)));
  const QByteArray bytes = text.toUtf8();
  if (!directory.isValid() || !file.open(QIODevice::WriteOnly) ||
      file.write(bytes) != bytes.size()) {
    qWarning() << "Cannot write the text to share:" << file.errorString();
    return {};
  }
  return file.fileName();
}

QJsonObject fileData(const QString& path, const QString& mimeType) {
  return {{QStringLiteral("urls"),
           QJsonArray{QUrl::fromLocalFile(path).toString()}},
          {QStringLiteral("mimeType"), mimeType}};
}

}  // namespace

QMenu* addShareMenu(QMenu* menu,
                    QAction* before,
                    const QString& path,
                    const QString& text) {
  const bool isFile = QFileInfo(path).isFile();
  const QString content = text.trimmed();
  if (!isFile && (!path.isEmpty() || content.isEmpty())) {
    return nullptr;
  }
  auto* share = new Purpose::Menu(menu);
  share->setObjectName(QStringLiteral("qhostty-share-menu"));
  share->setTitle(QCoreApplication::translate("ShareMenu", "Share"));
  share->setIcon(QIcon::fromTheme(QStringLiteral("document-share")));
  menu->insertMenu(before, share);

  // Only when the user opens the menu, because this loads the plugins.
  QObject::connect(share, &QMenu::aboutToShow, share, [=] {
    Purpose::AlternativesModel* model = share->model();
    if (!model->pluginType().isEmpty()) {
      return;
    }
    if (!isFile && isWebAddress(content)) {
      model->setInputData({{QStringLiteral("url"), content},
                           {QStringLiteral("title"), content}});
      model->setPluginType(QStringLiteral("ShareUrl"));
    } else {
      const QString file = isFile ? path : writeSharedText(text);
      if (file.isEmpty()) {
        return;
      }
      model->setInputData(
          fileData(file, isFile ? QMimeDatabase().mimeTypeForFile(file).name()
                                : QStringLiteral("text/plain")));
      model->setPluginType(QStringLiteral("Export"));
    }
    share->reload();
  });
  return share;
}
#else
QMenu* addShareMenu(QMenu*, QAction*, const QString&, const QString&) {
  return nullptr;
}
#endif

}  // namespace qhostty
