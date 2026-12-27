#include "SshHosts.h"
#include "SshLink.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using qhostty::SshLink;

class tst_SshLink final : public QObject {
  Q_OBJECT

 private slots:
  void makesCommand_data();
  void makesCommand();
  void rejectsLink_data();
  void rejectsLink();
  void listsHosts();
  void readsArguments_data();
  void readsArguments();
  void opensFolder();
  void copiesFiles();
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

void tst_SshLink::listsHosts() {
  const QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto write = [&directory](const QString& name,
                                  const QByteArray& contents) {
    QFile file(directory.filePath(name));
    return file.open(QIODevice::WriteOnly) &&
           file.write(contents) == contents.size();
  };
  QVERIFY(QDir(directory.path()).mkdir(QStringLiteral("config.d")));
  QVERIFY(write(QStringLiteral("config.d/work"), "Host work\n"));
  QVERIFY(write(QStringLiteral("config"),
                "# Host comment\n"
                "Include config.d/*\n"
                "Include config\n"
                "Host home  *.example.org !bad\n"
                "  HostName 192.0.2.1\n"
                "host = \"server-1\" home\n"
                "Host $(id) -oProxyCommand=id\n"
                "Host *\n"));

  QCOMPARE(qhostty::sshHosts(directory.filePath(QStringLiteral("config"))),
           (QStringList{QStringLiteral("work"), QStringLiteral("home"),
                        QStringLiteral("server-1")}));
  QVERIFY(
      qhostty::sshHosts(directory.filePath(QStringLiteral("none"))).isEmpty());
}

void tst_SshLink::readsArguments_data() {
  QTest::addColumn<QStringList>("arguments");
  QTest::addColumn<QString>("target");
  const auto row = [](const char* line, const char* target) {
    QTest::newRow(line) << QString::fromLatin1(line).split(u' ')
                        << QString::fromLatin1(target);
  };
  row("ssh host", "host");
  row("/usr/bin/ssh -vp 22 root@host uptime", "root@host (22)");
  row("ssh -p22 -l me -- host", "me@host (22)");
  row("ssh host -p 22", "host (22)");
  row("ssh -oUser=x -i key host", "host");
  row("ssh ssh://me@host:22", "me@host (22)");
  row("ssh -V", "");
  row("scp host", "");
}

void tst_SshLink::readsArguments() {
  QFETCH(const QStringList, arguments);
  QFETCH(const QString, target);
  const auto link = qhostty::SshLink::fromArguments(arguments);
  QCOMPARE(link ? link->displayName() : QString(), target);
}

void tst_SshLink::copiesFiles() {
  const auto command = [](const char* line, const QString& directory) {
    const auto link =
        SshLink::fromArguments(QString::fromLatin1(line).split(u' '));
    return link ? link->copyCommand(
                      {QStringLiteral("/tmp/it's"), QStringLiteral("/tmp/b")},
                      directory)
                : QString();
  };
  QCOMPARE(command("ssh host", {}),
           QStringLiteral(R"(scp -r -- '/tmp/it'\''s' '/tmp/b' 'host:')"));
  QCOMPARE(
      command("ssh -tvp 22 -i key -L 1:a:2 -J jump me@host",
              QStringLiteral("~/a b")),
      QStringLiteral(
          R"(scp -r -P 22 -i 'key' -J 'jump' -- '/tmp/it'\''s' '/tmp/b' 'me@host:a b/')"));
  QCOMPARE(command("ssh -4C ::1", QStringLiteral("/srv/")),
           QStringLiteral(
               R"(scp -r -4 -C -- '/tmp/it'\''s' '/tmp/b' '[::1]:/srv/')"));
}

void tst_SshLink::opensFolder() {
  const qhostty::SshLink link = {QStringLiteral("me"), QStringLiteral("host")};
  const QString command = link.command(QStringLiteral("/a 'b'; $c"));
  QVERIFY(command.startsWith(QStringLiteral("ssh -l me -t -- host '")));

  // What the server gets after the local shell read the command.
  QProcess shell;
  shell.start(QStringLiteral("sh"),
              {QStringLiteral("-c"),
               QStringLiteral("ssh() { printf %s \"$6\"; }; ") + command});
  QVERIFY(shell.waitForFinished());
  QCOMPARE(QString::fromUtf8(shell.readAllStandardOutput()),
           QStringLiteral(R"(cd '/a '\''b'\''; $c' && exec "$SHELL" -l)"));
}

QTEST_APPLESS_MAIN(tst_SshLink)
#include "tst_SshLink.moc"
