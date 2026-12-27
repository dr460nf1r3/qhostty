#include "CommandOptions.h"
#include "ContainerRuntime.h"
#include "Containers.h"

#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const qhostty::ContainerEngine& engine(QLatin1StringView program) {
  const auto& engines = qhostty::containerEngines();
  return **std::find_if(engines.cbegin(), engines.cend(),
                        [program](const qhostty::ContainerEngine* candidate) {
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
  const auto containers = qhostty::readContainers(
      output, engine(QLatin1StringView(program.toLatin1())));
  QCOMPARE(containers.size(), 3);
  QVERIFY(containers.at(0).command.startsWith(program + " exec -it "_L1));
  QCOMPARE(containers.at(1).container.displayName(), u"Distrobox: dev"_s);
  QCOMPARE(containers.at(1).command,
           "DBX_CONTAINER_MANAGER="_L1 + program + " distrobox enter dev"_L1);
  QCOMPARE(containers.at(2).container.displayName(), u"Toolbox: tbx"_s);
  QCOMPARE(containers.at(2).command, u"toolbox enter tbx"_s);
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
