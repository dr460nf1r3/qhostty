#include "TerminalStart.h"

#include <QtTest>

using qhostty::TerminalStart;

class TerminalStartTest final : public QObject {
  Q_OBJECT

 private slots:
  void replacesOnlySetFields();
  void replacesAllSetFields();
  void inheritsOnlyContextWithoutSource();
  void replacesDeletedDirectory();
};

namespace {

TerminalStart fullStart(ghostty_surface_context_e context) {
  return {.directory = QStringLiteral("/old"),
          .command = QStringLiteral("old"),
          .initialInput = QStringLiteral("old\n"),
          .fontSize = 9,
          .waitAfterCommand = true,
          .context = context,
          .ownConfig =
              std::make_shared<qhostty::OwnConfig>(qhostty::ConfigOptions())};
}

}  // namespace

void TerminalStartTest::replacesOnlySetFields() {
  const TerminalStart inherited = fullStart(GHOSTTY_SURFACE_CONTEXT_SPLIT);
  const TerminalStart start = inherited.overriddenBy({});
  QCOMPARE(start.directory, inherited.directory);
  QCOMPARE(start.command, inherited.command);
  QCOMPARE(start.initialInput, inherited.initialInput);
  QCOMPARE(start.fontSize, inherited.fontSize);
  QVERIFY(start.waitAfterCommand);
  QCOMPARE(start.context, GHOSTTY_SURFACE_CONTEXT_SPLIT);
  QCOMPARE(start.ownConfig, inherited.ownConfig);
}

void TerminalStartTest::replacesAllSetFields() {
  const TerminalStart other{.directory = QStringLiteral("/new"),
                            .command = QStringLiteral("new"),
                            .initialInput = QStringLiteral("new\n"),
                            .fontSize = 12,
                            .waitAfterCommand = true,
                            .context = GHOSTTY_SURFACE_CONTEXT_WINDOW,
                            .ownConfig = std::make_shared<qhostty::OwnConfig>(
                                qhostty::ConfigOptions())};
  const TerminalStart start =
      fullStart(GHOSTTY_SURFACE_CONTEXT_TAB).overriddenBy(other);
  QCOMPARE(start.directory, other.directory);
  QCOMPARE(start.command, other.command);
  QCOMPARE(start.initialInput, other.initialInput);
  QCOMPARE(start.fontSize, other.fontSize);
  QCOMPARE(start.ownConfig, other.ownConfig);
  // Where the terminal goes does not depend on what it starts.
  QCOMPARE(start.context, GHOSTTY_SURFACE_CONTEXT_TAB);
  QVERIFY(TerminalStart().overriddenBy(other).waitAfterCommand);
}

void TerminalStartTest::inheritsOnlyContextWithoutSource() {
  const TerminalStart start =
      TerminalStart::inheriting(nullptr, GHOSTTY_SURFACE_CONTEXT_TAB);
  QVERIFY(start.directory.isEmpty());
  QVERIFY(start.command.isEmpty());
  QVERIFY(start.initialInput.isEmpty());
  QCOMPARE(start.fontSize, 0);
  QVERIFY(!start.waitAfterCommand);
  QCOMPARE(start.context, GHOSTTY_SURFACE_CONTEXT_TAB);
  QVERIFY(start.ownConfig == nullptr);
}

void TerminalStartTest::replacesDeletedDirectory() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = directory.path();
  QCOMPARE(qhostty::existingDirectory(path), path);
  QVERIFY(directory.remove());
  QCOMPARE(qhostty::existingDirectory(path), QDir::homePath());
  // Empty means the configured directory.
  QCOMPARE(qhostty::existingDirectory({}), QString());
}

QTEST_APPLESS_MAIN(TerminalStartTest)
#include "tst_TerminalStart.moc"
