#include "SshLink.h"

#include <QTest>

using qhostty::SshLink;

class tst_SshLink final : public QObject {
  Q_OBJECT

 private slots:
  void makesCommand_data();
  void makesCommand();
  void rejectsLink_data();
  void rejectsLink();
};

void tst_SshLink::makesCommand_data() {
  QTest::addColumn<QString>("link");
  QTest::addColumn<QString>("command");

  QTest::newRow("host") << "ssh://example.org" << "ssh -- example.org";
  QTest::newRow("user and port")
      << "ssh://me@example.org:2222" << "ssh -p 2222 -l me -- example.org";
  QTest::newRow("password and path")
      << "ssh://me:secret@example.org/tmp?x=1" << "ssh -l me -- example.org";
  QTest::newRow("IPv6") << "ssh://[::1]" << "ssh -- ::1";
}

void tst_SshLink::makesCommand() {
  QFETCH(const QString, link);
  QFETCH(const QString, command);

  const std::optional<SshLink> target = SshLink::parse(link);
  QVERIFY(target.has_value());
  QCOMPARE(target->command(), command);
}

void tst_SshLink::rejectsLink_data() {
  QTest::addColumn<QString>("link");

  QTest::newRow("empty") << "";
  QTest::newRow("no host") << "ssh://";
  QTest::newRow("other scheme") << "https://example.org";
  QTest::newRow("option as host") << "ssh://-oProxyCommand=id";
  QTest::newRow("option as user") << "ssh://-oProxyCommand=id@example.org";
  QTest::newRow("command in user") << "ssh://a;id@example.org";
  QTest::newRow("encoded command in user") << "ssh://a%3Bid@example.org";
  QTest::newRow("encoded line feed in user") << "ssh://a%0Aid@example.org";
  QTest::newRow("substitution in user") << "ssh://$(id)@example.org";
  QTest::newRow("space in host") << "ssh://a%20b";
}

void tst_SshLink::rejectsLink() {
  QFETCH(const QString, link);

  QVERIFY(!SshLink::parse(link).has_value());
}

QTEST_APPLESS_MAIN(tst_SshLink)
#include "tst_SshLink.moc"
