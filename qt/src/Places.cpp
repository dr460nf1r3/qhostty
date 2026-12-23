#include "Places.h"

#include "SshLink.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>

#include <optional>

namespace qhostty {
namespace {

struct Place {
  QUrl url;
  QString title;
  bool isSystem = false;
  bool isHidden = false;
};

Place readPlace(QXmlStreamReader& xml) {
  Place place;
  place.url = QUrl(xml.attributes().value(QStringLiteral("href")).toString());
  // The nested elements are title, info, metadata and the flags of KDE.
  for (int depth = 1; depth > 0 && !xml.atEnd();) {
    const QXmlStreamReader::TokenType token = xml.readNext();
    if (token == QXmlStreamReader::EndElement) {
      --depth;
    } else if (token == QXmlStreamReader::StartElement) {
      const QString name = xml.name().toString();
      if (name == QStringLiteral("title")) {
        place.title = xml.readElementText();
      } else if (name == QStringLiteral("isSystemItem")) {
        place.isSystem = xml.readElementText() == QStringLiteral("true");
      } else if (name == QStringLiteral("IsHidden")) {
        place.isHidden = xml.readElementText() == QStringLiteral("true");
      } else {
        ++depth;
      }
    }
  }
  return place;
}

QString localName(const Place& place, const QString& path) {
  if (!place.isSystem && !place.title.isEmpty()) {
    return place.title;
  }
  // The file has the English names of the standard folders.
  if (QDir(path) == QDir::home()) {
    return QCoreApplication::translate("Places", "Home");
  }
  const QString name = QDir(path).dirName();
  return name.isEmpty() ? path : name;
}

std::optional<Preset> placePreset(const Place& place) {
  if (place.isHidden) {
    return std::nullopt;
  }
  if (place.url.isLocalFile()) {
    const QString path = place.url.toLocalFile();
    return Preset{localName(place, path), {}, path, TabColorRole::None};
  }
  if (place.url.scheme() != QStringLiteral("sftp") &&
      place.url.scheme() != QStringLiteral("fish")) {
    return std::nullopt;
  }
  QUrl url = place.url;
  url.setScheme(QStringLiteral("ssh"));
  const std::optional<SshLink> link = SshLink::parse(url.toString());
  if (!link) {
    return std::nullopt;
  }
  return Preset{place.title.isEmpty() ? link->displayName() : place.title,
                link->command(place.url.path()),
                {},
                TabColorRole::None};
}

}  // namespace

QList<Preset> placePresets(const QString& bookmarkFile) {
  QFile file(bookmarkFile);
  // Without KDE, there is no such file.
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QList<Preset> presets;
  QXmlStreamReader xml(&file);
  while (!xml.atEnd()) {
    if (xml.readNext() == QXmlStreamReader::StartElement &&
        xml.name() == QStringLiteral("bookmark")) {
      if (const std::optional<Preset> preset = placePreset(readPlace(xml))) {
        presets.append(*preset);
      }
    }
  }
  if (xml.hasError()) {
    qWarning() << "Cannot read all places:" << xml.errorString();
  }
  return presets;
}

QList<Preset> placePresets() {
  return placePresets(
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
      QStringLiteral("/user-places.xbel"));
}

}  // namespace qhostty
