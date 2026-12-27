#include "TabTitle.h"

#include <QDir>
#include <QFileInfo>

namespace qhostty {
namespace {

const QString localKey = QStringLiteral("TabTitleFormat");
const QString remoteKey = QStringLiteral("RemoteTabTitleFormat");

QString shortPath(const QString& directory) {
  const QString home = QDir::homePath();
  return directory == home || directory.startsWith(home + u'/')
             ? u'~' + directory.mid(home.size())
             : directory;
}

QString folderName(const QString& directory) {
  const QString path = shortPath(directory);
  const QString name = QFileInfo(path).fileName();
  // The root folder has no name.
  return name.isEmpty() ? path : name;
}

}  // namespace

TabTitleFormat TabTitleFormat::load(QSettings& settings) {
  return {settings.value(localKey).toString(),
          settings.value(remoteKey).toString()};
}

bool TabTitleFormat::save(QSettings& settings) const {
  settings.setValue(localKey, local);
  settings.setValue(remoteKey, remote);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

QString TabTitleFormat::format(const TabPlace& place,
                               const QString& title) const {
  const QString& format = place.host.isEmpty() ? local : remote;
  QString result;
  for (qsizetype index = 0; index < format.size(); ++index) {
    const char16_t character = format.at(index).unicode();
    if (character != u'%' || index + 1 == format.size()) {
      result += character;
      continue;
    }
    const char16_t placeholder = format.at(++index).unicode();
    switch (placeholder) {
      case u'd':
        result += folderName(place.directory);
        break;
      case u'D':
        result += shortPath(place.directory);
        break;
      case u'n':
        result += place.program;
        break;
      case u'h':
        result += place.host;
        break;
      case u'c':
        result += place.container ? place.container->name : QString();
        break;
      case u'u':
        result += place.user;
        break;
      case u'w':
        result += title;
        break;
      case u'%':
        result += u'%';
        break;
      default:
        result += character;
        result += placeholder;
        break;
    }
  }
  return result.simplified();
}

}  // namespace qhostty
