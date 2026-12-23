#include "SingleInstance.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

#include <chrono>
#include <future>

class SingleInstanceTest final : public QObject {
  Q_OBJECT

 private slots:
  void forwardsActivationRequests();
  void repliesBeforeTheActivation();
};

void SingleInstanceTest::forwardsActivationRequests() {
  const QString name = QStringLiteral("qhostty-test-") +
                       QUuid::createUuid().toString(QUuid::WithoutBraces);
  SingleInstance primary(name);
  QCOMPARE(primary.start({QStringLiteral("qhostty")}, QStringLiteral("/tmp")),
           SingleInstance::StartResult::Primary);
  QVERIFY(primary.isPrimary());

  QSignalSpy activations(&primary, &SingleInstance::activationRequested);
  const QStringList arguments{QStringLiteral("qhostty"),
                              QStringLiteral("--working-directory=/var"),
                              QStringLiteral("-e"), QStringLiteral("printf"),
                              QStringLiteral("hello world")};
  auto secondary = std::async(std::launch::async, [name, arguments] {
    SingleInstance instance(name);
    return instance.start(arguments, QStringLiteral("/home"),
                          std::chrono::seconds(3));
  });

  QTRY_COMPARE_WITH_TIMEOUT(activations.size(), 1, 3000);
  QCOMPARE(secondary.get(), SingleInstance::StartResult::Forwarded);
  const QList<QVariant> activation = activations.takeFirst();
  QCOMPARE(activation.at(0).toStringList(), arguments);
  QCOMPARE(activation.at(1).toString(), QStringLiteral("/home"));
}

void SingleInstanceTest::repliesBeforeTheActivation() {
  const QString name = QStringLiteral("qhostty-test-") +
                       QUuid::createUuid().toString(QUuid::WithoutBraces);
  SingleInstance primary(name);
  QCOMPARE(primary.start({}, QStringLiteral("/tmp")),
           SingleInstance::StartResult::Primary);

  std::future<SingleInstance::StartResult> secondary;
  bool replied = false;
  connect(&primary, &SingleInstance::activationRequested, this, [&] {
    // The activation is still running.
    replied = secondary.wait_for(std::chrono::seconds(2)) ==
              std::future_status::ready;
  });
  secondary = std::async(std::launch::async, [name] {
    SingleInstance instance(name);
    return instance.start({QStringLiteral("qhostty")}, QStringLiteral("/tmp"),
                          std::chrono::seconds(3));
  });
  QTRY_VERIFY_WITH_TIMEOUT(replied, 4000);
  QCOMPARE(secondary.get(), SingleInstance::StartResult::Forwarded);
}

int main(int argc, char** argv) {
  QCoreApplication application(argc, argv);
  SingleInstanceTest test;
  return QTest::qExec(&test, argc, argv);
}

#include "tst_SingleInstance.moc"
