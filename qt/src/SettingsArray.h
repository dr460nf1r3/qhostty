#pragma once

#include <QList>
#include <QSettings>
#include <QString>

#include <type_traits>

namespace qhostty {

// The list of what readOne(settings) returns for each entry of the array.
template <typename ReadOne>
[[nodiscard]] auto readSettingsArray(const QString& key, ReadOne readOne) {
  QList<std::invoke_result_t<ReadOne, const QSettings&>> list;
  QSettings settings;
  const int count = settings.beginReadArray(key);
  for (int index = 0; index < count; ++index) {
    settings.setArrayIndex(index);
    list.append(readOne(settings));
  }
  settings.endArray();
  return list;
}

// Calls writeOne(settings, value) for each value. False if the settings cannot
// be written.
template <typename T, typename WriteOne>
[[nodiscard]] bool writeSettingsArray(const QString& key,
                                      const QList<T>& list,
                                      WriteOne writeOne) {
  QSettings settings;
  // A shorter array leaves old entries behind.
  settings.remove(key);
  settings.beginWriteArray(key, static_cast<int>(list.size()));
  for (int index = 0; index < list.size(); ++index) {
    settings.setArrayIndex(index);
    writeOne(settings, list.at(index));
  }
  settings.endArray();
  settings.sync();
  return settings.status() == QSettings::NoError;
}

}  // namespace qhostty
