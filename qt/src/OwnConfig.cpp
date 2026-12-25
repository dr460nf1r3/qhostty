#include "OwnConfig.h"

#include <QJsonArray>

namespace qhostty {

namespace {
const QString directoryKey = QStringLiteral("directory");
const QString optionsKey = QStringLiteral("options");
}  // namespace

QJsonObject ConfigOptions::toJson() const {
  return {{directoryKey, directory},
          {optionsKey, QJsonArray::fromStringList(options)}};
}

ConfigOptions ConfigOptions::fromJson(const QJsonObject& state) {
  ConfigOptions result;
  result.directory = state.value(directoryKey).toString();
  const QJsonArray saved = state.value(optionsKey).toArray();
  for (const QJsonValue& option : saved) {
    result.options.append(option.toString());
  }
  return result;
}

bool OwnConfig::load(const DesktopConfig& desktop, bool opaque) {
  GhosttyConfig config =
      GhosttyConfig::load(desktop, m_options.options, m_options.directory);
  if (!config) {
    return false;
  }
  m_config = std::move(config);
  m_opaque =
      opaque ? GhosttyConfig::load(
                   desktop,
                   m_options.options +
                       QStringList{QStringLiteral("--background-opacity=1")},
                   m_options.directory)
             : GhosttyConfig();
  return true;
}

}  // namespace qhostty
