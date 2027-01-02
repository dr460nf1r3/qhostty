#include "CommandOptions.h"
#include "ContainerRuntime.h"
#include "Containers.h"

#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const qhostty::ContainerSource& source(QStringView program) {
  const auto& sources = qhostty::containerSources();
  return **std::find_if(sources.cbegin(), sources.cend(),
                        [program](const qhostty::ContainerSource* candidate) {
                          return candidate->program() == program;
                        });
}

QStringList words(const char* line) {
  return QString::fromLatin1(line).split(u' ');
}

}  // namespace

class ContainersTest final : public QObject {
  Q_OBJECT

 private slots:
  void readsOptions();
  void findsRuntime_data();
  void findsRuntime();
  void readsList_data();
  void readsList();
  void readsMachines();
  void rejectsIds();
  void entersContainer_data();
  void entersContainer();
  void keepsColor();
};

void ContainersTest::readsOptions() {
  const qhostty::CommandOptions options = qhostty::readOptions(
      words("tool -vp 22 -p23 --user me --env=A=b -- host -x"), 1, "p"_L1,
      {"user"_L1});
  QCOMPARE(options.operand, 8);
  QCOMPARE(options.value(u"p"), u"23"_s);
  QCOMPARE(options.value(u"user"), u"me"_s);
  QCOMPARE(options.value(u"env"), u"A=b"_s);
  QCOMPARE(options.options.constFirst().name, u"v"_s);
  // No value and no operand.
  QCOMPARE(qhostty::readOptions(words("tool -p"), 1, "p"_L1).operand, 2);
  QCOMPARE(qhostty::readOptions({}, 1, "p"_L1).operand, 0);
}

void ContainersTest::findsRuntime_data() {
  QTest::addColumn<QStringList>("arguments");
  QTest::addColumn<QString>("runtime");
  QTest::addColumn<QString>("container");
  const auto row = [](const char* line, const char* runtime,
                      const char* container) {
    QTest::newRow(line) << words(line) << QString::fromLatin1(runtime)
                        << QString::fromLatin1(container);
  };
  row("/bin/sh /usr/bin/distrobox enter dev", "Distrobox", "");
  row("/usr/bin/distrobox-enter dev", "Distrobox", "");
  row("toolbox enter", "Toolbox", "");
  row("podman --log-level error exec --interactive --detach-keys= --user me "
      "--tty --workdir /home/me --env A=b dev /bin/sh -c true",
      "Podman", "dev");
  row("/usr/bin/docker container exec -itu root -w/ web bash", "Docker", "web");
  row("podman ps", "Podman", "");
  row("machinectl -q shell --uid me -E A=b root@arch /bin/sh", "nspawn",
      "arch");
  row("machinectl login arch", "nspawn", "arch");
  row("machinectl shell", "nspawn", "");
  row("machinectl shell me@.host", "nspawn", "");
  row("machinectl status arch", "nspawn", "");
  row("systemd-nspawn -bD /var/lib/machines/arch/", "nspawn", "arch");
  row("systemd-nspawn --bind /a -i /images/dev.raw -M web", "nspawn", "web");
  row("systemd-nspawn --image=/images/dev.raw", "nspawn", "dev");
  row("bash", "", "");
}

void ContainersTest::findsRuntime() {
  QFETCH(const QStringList, arguments);
  QFETCH(const QString, runtime);
  QFETCH(const QString, container);
  const qhostty::ContainerRuntime* found = qhostty::runtimeOfProcess(arguments);
  QCOMPARE(found == nullptr ? QString() : found->displayName(), runtime);
  QCOMPARE(found == nullptr ? QString() : found->enteredContainer(arguments),
           container);
}

void ContainersTest::readsList_data() {
  QTest::addColumn<QString>("program");
  QTest::addColumn<QByteArray>("output");

  QTest::newRow("Podman 4")
      << u"podman"_s
      << QByteArray(
             "web\trunning\tmap[]\n"
             "old\texited\tmap[]\n"
             "dev\tcreated\tmap[a:b manager:distrobox]\n"
             "tbx\texited\tmap[com.github.containers.toolbox:true]\n"
             "$(id)\trunning\tmap[]\n\nbroken\n");
  QTest::newRow("Docker")
      << u"docker"_s
      << QByteArray(
             "web\trunning\t\n"
             "old\texited\ta=b\n"
             "dev\tcreated\ta=b,manager=distrobox\n"
             "tbx\texited\tcom.github.containers.toolbox=true,x=\n");
}

void ContainersTest::readsList() {
  QFETCH(const QString, program);
  QFETCH(const QByteArray, output);
  const QList<qhostty::Container> containers = source(program).readList(output);
  QCOMPARE(containers.size(), 3);
  QVERIFY(
      containers.at(0).enterCommand({}).startsWith(program + " exec -it "_L1));
  QCOMPARE(containers.at(1).displayName(), u"Distrobox: dev"_s);
  QCOMPARE(containers.at(1).enterCommand({}),
           "DBX_CONTAINER_MANAGER="_L1 + program + " distrobox enter dev"_L1);
  QCOMPARE(containers.at(2).displayName(), u"Toolbox: tbx"_s);
  QCOMPARE(containers.at(2).enterCommand({}), u"toolbox enter tbx"_s);
  for (const qhostty::Container& container : containers) {
    QCOMPARE(qhostty::Container::fromId(container.id()), container);
  }
}

void ContainersTest::readsMachines() {
  // Also a virtual machine, and a container of another program.
  const QList<qhostty::Container> containers =
      source(u"machinectl")
          .readList(
              "arch container systemd-nspawn arch   -    10.0.0.2\xe2\x80\xa6\n"
              "win  vm        libvirt-qemu   -      -    -\n"
              "lxc  container lxc            debian 13   -\n"
              "$(id) container systemd-nspawn -     -    -\n");
  QCOMPARE(containers.size(), 1);
  QCOMPARE(containers.first().displayName(), u"nspawn: arch"_s);
  QCOMPARE(qhostty::Container::fromId(containers.first().id()),
           containers.first());
  QCOMPARE(source(u"machinectl").readList({}).size(), 0);
  // A password dialog closes the menu.
  QVERIFY(
      source(u"machinectl").listArguments().contains(u"--no-ask-password"_s));
}

void ContainersTest::rejectsIds() {
  QVERIFY(!qhostty::Container::fromId({}));
  QVERIFY(!qhostty::Container::fromId(u"other//web"_s));
  QVERIFY(!qhostty::Container::fromId(u"podman/podman/$(id)"_s));
  QVERIFY(qhostty::Container::fromId(u"podman//web"_s).has_value());
}

void ContainersTest::entersContainer_data() {
  QTest::addColumn<QString>("id");
  QTest::addColumn<QString>("command");
  QTest::addColumn<QString>("directory");
  QTest::addColumn<QString>("user");
  QTest::addColumn<QString>("expected");
  const QString nspawn = u"machinectl/machinectl/arch"_s;
  const QString shell =
      u"machinectl shell --setenv=TERM=xterm-256color "
      "--setenv=COLORTERM=truecolor "_s;
  QTest::newRow("nspawn") << nspawn << u""_s << u""_s << u""_s
                          << shell + "arch"_L1;
  QTest::newRow("nspawn user")
      << nspawn << u"top -d 1"_s << u"~/a b"_s << u"me"_s
      << shell +
             R"(--uid='me' arch /bin/sh -c 'cd -- ~/'\''a b'\''; top -d 1')"_L1;
  QTest::newRow("nspawn folder")
      << nspawn << u""_s << u"/srv"_s << u"$(id)"_s
      << shell +
             R"(--uid='$(id)' arch /bin/sh -c 'cd -- '\''/srv'\''; exec "${SHELL:-sh}" -l')"_L1;
  QTest::newRow("Podman user")
      << u"podman/podman/web"_s << u"id"_s << u""_s << u"me"_s
      << u"podman exec -it -e TERM=xterm-256color -e COLORTERM=truecolor "
         "--user='me' web sh -c 'id'"_s;
  QTest::newRow("Distrobox")
      << u"distrobox/podman/dev"_s << u"id"_s << u""_s << u""_s
      << u"DBX_CONTAINER_MANAGER=podman distrobox enter "
         "dev -- sh -c 'id'"_s;
  QTest::newRow("Toolbox") << u"toolbox/podman/tbx"_s << u"id"_s << u""_s
                           << u""_s
                           << u"toolbox run --container tbx sh -c 'id'"_s;
}

void ContainersTest::entersContainer() {
  QFETCH(const QString, id);
  QFETCH(const QString, command);
  QFETCH(const QString, directory);
  QFETCH(const QString, user);
  QFETCH(const QString, expected);
  const auto container = qhostty::Container::fromId(id);
  QVERIFY(container.has_value());
  QCOMPARE(container->enterCommand(
               {.command = command, .directory = directory, .user = user}),
           expected);
}

void ContainersTest::keepsColor() {
  const qhostty::ContainerRuntime* runtime =
      qhostty::containerRuntimes().constFirst();
  const qhostty::Container container{u"fedora"_s, runtime};
  QVERIFY(container.colorRole() != qhostty::TabColorRole::None);
  QCOMPARE(container.colorRole(),
           (qhostty::Container{u"fedora"_s, runtime}.colorRole()));
}

QTEST_MAIN(ContainersTest)
#include "tst_Containers.moc"
