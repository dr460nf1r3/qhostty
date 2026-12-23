#include "settings/ConfigSchema.h"

#include <QDebug>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace qhostty {

namespace {

constexpr int schemaVersion = 1;

// Null if the file is missing or not valid.
QJsonObject loadSchema(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Cannot open the configuration schema:" << file.errorString();
    return {};
  }
  QJsonParseError error;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &error);
  if (error.error != QJsonParseError::NoError) {
    qWarning() << "Cannot read the configuration schema:"
               << error.errorString();
    return {};
  }
  const QJsonObject schema = document.object();
  return schema.value(QStringLiteral("version")).toInt() == schemaVersion
             ? schema
             : QJsonObject();
}

QStringList toStrings(const QJsonValue& array) {
  QStringList result;
  const QJsonArray values = array.toArray();
  for (const QJsonValue& value : values) {
    result.append(value.toString());
  }
  return result;
}

OptionKind kindFromName(const QString& name) {
  static const QHash<QString, OptionKind> kinds = {
      {QStringLiteral("bool"), OptionKind::Bool},
      {QStringLiteral("int"), OptionKind::Int},
      {QStringLiteral("float"), OptionKind::Float},
      {QStringLiteral("enum"), OptionKind::Enum},
      {QStringLiteral("flags"), OptionKind::Flags},
      {QStringLiteral("string"), OptionKind::String},
      {QStringLiteral("color"), OptionKind::Color},
      {QStringLiteral("duration"), OptionKind::Duration},
      {QStringLiteral("path"), OptionKind::Path},
      {QStringLiteral("theme"), OptionKind::Theme},
      {QStringLiteral("palette"), OptionKind::Palette},
      {QStringLiteral("keybind"), OptionKind::Keybind},
  };
  return kinds.value(name, OptionKind::Text);
}

ConfigOption toOption(const QJsonObject& object) {
  ConfigOption option;
  option.key = object.value(QStringLiteral("key")).toString();
  option.kind = kindFromName(object.value(QStringLiteral("kind")).toString());
  option.type = object.value(QStringLiteral("type")).toString();
  option.optional = object.value(QStringLiteral("optional")).toBool();
  option.repeatable = object.value(QStringLiteral("repeatable")).toBool();
  if (object.contains(QStringLiteral("min"))) {
    option.minimum = object.value(QStringLiteral("min")).toDouble();
    option.maximum = object.value(QStringLiteral("max")).toDouble();
  }
  option.values = toStrings(object.value(QStringLiteral("values")));
  option.docs = object.value(QStringLiteral("docs")).toString();
  return option;
}

}  // namespace

QStringList loadSchemaNames(const QString& list, const QString& path) {
  return toStrings(loadSchema(path).value(list));
}

QList<ConfigOption> loadConfigSchema(const QString& path) {
  QList<ConfigOption> options;
  const QJsonArray values =
      loadSchema(path).value(QStringLiteral("options")).toArray();
  for (const QJsonValue& value : values) {
    const ConfigOption option = toOption(value.toObject());
    if (!option.key.isEmpty()) {
      options.append(option);
    }
  }
  return options;
}

}  // namespace qhostty
