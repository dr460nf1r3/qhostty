#include "settings/ConfigSchema.h"
#include "settings/SettingsHints.h"

#include <QtTest>

class ConfigSchemaTest final : public QObject {
  Q_OBJECT

 private slots:
  void loadsAllOptions();
  void mapsKinds();
  void appliesHints();
};

using qhostty::ConfigOption;

namespace {
qhostty::ConfigOption find(const QList<qhostty::ConfigOption>& options,
                           const QString& key) {
  for (const auto& option : options) {
    if (option.key == key) {
      return option;
    }
  }
  return {};
}
}  // namespace

void ConfigSchemaTest::loadsAllOptions() {
  const auto options = qhostty::loadConfigSchema();
  QVERIFY(options.size() > 150);
  for (const auto& option : options) {
    QVERIFY2(!option.docs.isEmpty(), qPrintable(option.key));
  }
}

void ConfigSchemaTest::mapsKinds() {
  const auto options = qhostty::loadConfigSchema();
  QCOMPARE(find(options, QStringLiteral("font-size")).kind,
           qhostty::OptionKind::Float);
  QCOMPARE(find(options, QStringLiteral("background")).kind,
           qhostty::OptionKind::Color);
  const auto bell = find(options, QStringLiteral("bell-features"));
  QCOMPARE(bell.kind, qhostty::OptionKind::Flags);
  QVERIFY(bell.values.contains(QStringLiteral("audio")));
  const auto close = find(options, QStringLiteral("confirm-close-surface"));
  QCOMPARE(close.kind, qhostty::OptionKind::Enum);
  QVERIFY(close.values.contains(QStringLiteral("always")));
  QVERIFY(find(options, QStringLiteral("font-family")).repeatable);
  QVERIFY(find(options, QStringLiteral("keybind")).repeatable);
  QVERIFY(qhostty::loadSchemaNames(QStringLiteral("actions"))
              .contains(QStringLiteral("new_split")));
  QVERIFY(qhostty::loadSchemaNames(QStringLiteral("keys"))
              .contains(QStringLiteral("arrow_left")));
  const auto cursor = find(options, QStringLiteral("cursor-style"));
  QCOMPARE(cursor.kind, qhostty::OptionKind::Enum);
  QVERIFY(cursor.values.contains(QStringLiteral("block")));
}

// CI warns if the hints no longer match the documentation of Ghostty.
void ConfigSchemaTest::appliesHints() {
  ConfigOption option;
  option.key = QStringLiteral("gtk-wide-tabs");
  option.values = {QStringLiteral("a"), QStringLiteral("b")};
  option.docs = QStringLiteral("The first\nline. The rest.");
  ConfigOption hidden;
  hidden.key = QStringLiteral("gtk-titlebar");
  ConfigOption exact;
  exact.key = QStringLiteral("link");
  ConfigOption similar;
  similar.key = QStringLiteral("link-url");
  const QJsonArray corrections = {
      QJsonArray{QStringLiteral("The first line."), QStringLiteral("Changed.")},
      QJsonArray{QStringLiteral("Not there."), QString()}};
  const QJsonObject hints = {
      {QStringLiteral("hidden"),
       QJsonArray{QStringLiteral("gtk-"), QStringLiteral("link")}},
      {QStringLiteral("shown"), QJsonArray{option.key}},
      {QStringLiteral("hiddenValues"),
       QJsonObject{{option.key, QJsonArray{QStringLiteral("b")}}}},
      {QStringLiteral("corrections"),
       QJsonObject{{option.key, corrections}}}};

  const auto options =
      qhostty::visibleOptions({option, hidden, exact, similar}, hints);
  QCOMPARE(options.size(), 2);
  QCOMPARE(options[0].key, option.key);
  QCOMPARE(options[0].values, QStringList{QStringLiteral("a")});
  QCOMPARE(options[0].docs, QStringLiteral("Changed. The rest."));
  QCOMPARE(options[1].key, similar.key);

  QVERIFY(!qhostty::loadSettingsHints().isEmpty());
}

QTEST_GUILESS_MAIN(ConfigSchemaTest)
#include "tst_ConfigSchema.moc"
