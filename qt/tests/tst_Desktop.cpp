#include "ClipboardPreview.h"
#include "DesktopColors.h"
#include "DropText.h"
#include "FileDrop.h"
#include "LauncherProgress.h"
#include "ConfigReader.h"
#include "FileLocation.h"
#include "GhosttyConfig.h"
#include "QuickTerminal.h"
#include "ShortcutTranslation.h"
#include "TestSupport.h"

#include <QApplication>
#include <QDir>
#include <QMimeData>
#include <QPalette>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QUrl>
#include <QtTest>

#include <optional>

namespace {

struct EnumeratedBinding {
  int count = 0;
  ghostty_input_trigger_s trigger = {};
  QString action;
};

bool captureGlobalBinding(void* userdata,
                          ghostty_input_trigger_s trigger,
                          const char* action,
                          uintptr_t actionLength) {
  auto* result = static_cast<EnumeratedBinding*>(userdata);
  ++result->count;
  result->trigger = trigger;
  result->action =
      QString::fromUtf8(action, static_cast<qsizetype>(actionLength));
  return true;
}

}  // namespace

class DesktopTest final : public QObject {
  Q_OBJECT

 private slots:
  void calculatesQuickTerminalGeometry();
  void enumeratesGlobalBindings();
  void buildsDropText();
  void changesToDroppedFolder();
  void takesColorsFromDesktop();
  void findsLocalPaths();
  void opensEditorsAtLine();
  void prefersUserFont();
  void previewsClipboardText();
  void sumsLauncherProgress();
};

void DesktopTest::calculatesQuickTerminalGeometry() {
  QuickTerminalSettings settings;
  const QRect landscape(100, 50, 1920, 1080);
  QCOMPARE(settings.geometry(landscape), QRect(100, 50, 1920, 400));

  settings.position = QuickTerminalSettings::Position::Left;
  QCOMPARE(settings.geometry(landscape), QRect(100, 50, 400, 1080));

  settings.position = QuickTerminalSettings::Position::Top;
  settings.size.primary.tag = GHOSTTY_QUICK_TERMINAL_SIZE_PERCENTAGE;
  settings.size.primary.value.percentage = 50;
  settings.size.secondary.tag = GHOSTTY_QUICK_TERMINAL_SIZE_PIXELS;
  settings.size.secondary.value.pixels = 800;
  QCOMPARE(settings.geometry(landscape), QRect(660, 50, 800, 540));

  settings = {};
  settings.position = QuickTerminalSettings::Position::Center;
  QCOMPARE(settings.geometry(QRect(0, 0, 1080, 1920)),
           QRect(340, 560, 400, 800));
}

void DesktopTest::enumeratesGlobalBindings() {
  QTemporaryFile file;
  QVERIFY(file.open());
  QCOMPARE(file.write("keybind = global:ctrl+shift+g=toggle_quick_terminal\n"),
           52);
  QVERIFY(file.flush());

  ghostty_config_t config = ghostty_config_new();
  QVERIFY(config != nullptr);
  const QByteArray path = file.fileName().toUtf8();
  ghostty_config_load_file(config, path.constData());
  ghostty_config_finalize(config);

  EnumeratedBinding binding;
  ghostty_config_enumerate_global_keybinds(config, &binding,
                                           &captureGlobalBinding);
  QCOMPARE(binding.count, 1);
  QCOMPARE(binding.action, QStringLiteral("toggle_quick_terminal"));
  QCOMPARE(binding.trigger.tag, GHOSTTY_TRIGGER_UNICODE);
  QCOMPARE(binding.trigger.key.unicode, static_cast<uint32_t>('g'));
  QVERIFY(binding.trigger.mods & GHOSTTY_MODS_CTRL);
  QVERIFY(binding.trigger.mods & GHOSTTY_MODS_SHIFT);
  QCOMPARE(qhostty::shortcutForTrigger(binding.trigger),
           QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier,
                                        Qt::Key_G)));
  ghostty_config_free(config);
}

void DesktopTest::buildsDropText() {
  QCOMPARE(ghosttyShellEscape(QStringLiteral("a b'$(c)")),
           QStringLiteral("a\\ b\\'\\$\\(c\\)"));

  QMimeData files;
  files.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/my file")),
                 QUrl::fromLocalFile(QStringLiteral("/tmp/b"))});
  QCOMPARE(ghosttyDropText(files), QStringLiteral("/tmp/my\\ file /tmp/b"));

  QMimeData text;
  text.setText(QStringLiteral("echo hi"));
  QCOMPARE(ghosttyDropText(text), QStringLiteral("echo hi"));
}

void DesktopTest::changesToDroppedFolder() {
  QCOMPARE(qhostty::changeDirectoryInput(QStringLiteral("/a b/it's")),
           QStringLiteral("\x05\x15 cd '/a b/it'\\''s'\r"));
  QVERIFY(qhostty::changeDirectoryInput(QStringLiteral("/a\rb")).isEmpty());
  QVERIFY(qhostty::changeDirectoryInput(QStringLiteral("/a\x1b")).isEmpty());

  QMimeData mime;
  QVERIFY(!qhostty::hasOnlyLocalFiles(mime));
  mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp"))});
  QVERIFY(qhostty::hasOnlyLocalFiles(mime));
  mime.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp")),
                QUrl(QStringLiteral("https://example.com"))});
  QVERIFY(!qhostty::hasOnlyLocalFiles(mime));
}

void DesktopTest::takesColorsFromDesktop() {
  const QPalette previous = QApplication::palette();
  const auto restore =
      qScopeGuard([&previous] { QApplication::setPalette(previous); });
  QPalette palette = previous;
  palette.setColor(QPalette::Base, QColor(0x10, 0x20, 0x30));
  QApplication::setPalette(palette);

  ghostty_config_t config = configFromText(qhostty::desktopColorConfig());
  QVERIFY(config != nullptr);
  const auto free = qScopeGuard([config] { ghostty_config_free(config); });
  QCOMPARE(ghostty_config_diagnostics_count(config), 0U);
  ghostty_config_color_s background = {};
  QVERIFY(ghostty_config_get(config, &background, "background",
                             qstrlen("background")));
  QCOMPARE(QColor(background.r, background.g, background.b),
           palette.color(QPalette::Base));
}

void DesktopTest::findsLocalPaths() {
  QTemporaryDir directory;
  const QString root = QFileInfo(directory.path()).canonicalFilePath();
  QVERIFY(QDir(root).mkpath(QStringLiteral("src")));
  const QStringList names{QStringLiteral("src/a.cpp"),
                          QStringLiteral("two words.txt")};
  for (const QString& name : names) {
    QFile file(root + u'/' + name);
    QVERIFY(file.open(QIODevice::WriteOnly));
  }
  const auto at = [&root](const QString& text, const QString& marker) {
    return qhostty::localFileAt(text, text.indexOf(marker), root).path;
  };
  const QString source = root + QStringLiteral("/src/a.cpp");
  const QString words = root + QStringLiteral("/two words.txt");

  QCOMPARE(at(QStringLiteral("x\nin src/a.cpp:12:3: error\ny"),
              QStringLiteral("a.cpp")),
           source);
  QCOMPARE(at(QStringLiteral("(see src/a.cpp)."), QStringLiteral("src")),
           source);
  QCOMPARE(at(QStringLiteral("--file=src/a.cpp"), QStringLiteral("cpp")),
           source);
  QCOMPARE(at(QUrl::fromLocalFile(source).toString(), QStringLiteral("a.cpp")),
           source);
  QCOMPARE(at(QStringLiteral("'two words.txt'  src"), QStringLiteral("words")),
           words);
  QCOMPARE(at(QStringLiteral("cat two\\ words.txt"), QStringLiteral("words")),
           words);
  QCOMPARE(qhostty::localFile(QStringLiteral("two words.txt"), root).path, words);

  QVERIFY(
      at(QStringLiteral("in src/b.cpp"), QStringLiteral("b.cpp")).isEmpty());
  QVERIFY(at(QStringLiteral("a src"), QStringLiteral(" ")).isEmpty());
  QVERIFY(
      qhostty::localFileAt(QStringLiteral("src"), -1, root).path.isEmpty());
  QVERIFY(qhostty::localFile(QStringLiteral("src"), {}).path.isEmpty());

  using qhostty::FileLocation;
  const auto location = [&root](const QString& text) {
    return qhostty::localFileAt(text, text.indexOf(u'a'), root);
  };
  QCOMPARE(location(QStringLiteral("src/a.cpp:12:3: error")),
           (FileLocation{source, 12, 3}));
  QCOMPARE(location(QStringLiteral("src/a.cpp:12:int main() {")),
           (FileLocation{source, 12}));
  QCOMPARE(location(QStringLiteral("(src/a.cpp:7)")),
           (FileLocation{source, 7}));
  QCOMPARE(location(QStringLiteral("src/a.cpp")), (FileLocation{source}));
}

void DesktopTest::opensEditorsAtLine() {
  const qhostty::FileLocation file{QStringLiteral("/a b.cpp"), 12, 3};
  QCOMPARE(
      qhostty::editorArguments(QStringLiteral("org.kde.kate"), file),
      (QStringList{QStringLiteral("--line"), QStringLiteral("12"),
                   QStringLiteral("--column"), QStringLiteral("3"),
                   file.path}));
  QCOMPARE(qhostty::editorArguments(QStringLiteral("org.kde.kdevelop"),
                                    {file.path, 12}),
           (QStringList{QStringLiteral("/a b.cpp:12:1")}));
  QVERIFY(!qhostty::editorArguments(QStringLiteral("org.gimp.GIMP"), file));
  QVERIFY(!qhostty::editorArguments(QStringLiteral("org.kde.kate"),
                                    {file.path}));
}

void DesktopTest::prefersUserFont() {
  qhostty::DesktopConfig desktop;
  desktop.defaults = "font-size = 17\n";
  desktop.fontFamily = "Desktop Mono";
  const auto fontSize = [](const GhosttyConfig& config) {
    return qhostty::configValue<float>(config.handle(), "font-size");
  };
  {
    const ConfigHome home("cursor-style = bar\n");
    QVERIFY(home.isValid());
    const GhosttyConfig config = GhosttyConfig::load(desktop);
    QVERIFY(ghostty_config_has_font_family(config.handle()));
    QCOMPARE(fontSize(config), 17.0F);
    QVERIFY(
        !ghostty_config_has_font_family(GhosttyConfig::load().handle()));
  }
  {
    const ConfigHome home("font-family = Mine\nfont-size = 9\n");
    QVERIFY(home.isValid());
    QCOMPARE(fontSize(GhosttyConfig::load(desktop)), 9.0F);
  }
}

void DesktopTest::previewsClipboardText() {
  using qhostty::clipboardPreview;
  QCOMPARE(clipboardPreview(QStringLiteral("ls -l\n\tä🙂")),
           QStringLiteral("ls -l\n\tä🙂"));
  QCOMPARE(clipboardPreview(QStringLiteral("a\x1b[0m\r\x7f")),
           QStringLiteral("a\u241b[0m\u240d\u2421"));
  QCOMPARE(clipboardPreview(QStringLiteral("a\u202eb\u200bc\u0085")),
           QStringLiteral("a<U+202E>b<U+200B>c<U+0085>"));

  QCOMPARE(clipboardPreview(QString(500, u'x')), QString(500, u'x'));
  const QString cut = clipboardPreview(QString(503, u'x'));
  QVERIFY(cut.startsWith(QString(500, u'x') + u'\n'));
  QVERIFY(cut.contains(u'3'));
  QVERIFY(clipboardPreview(QString(100, u'\n')).count(u'\n') < 20);
}

void DesktopTest::sumsLauncherProgress() {
  LauncherProgress progress(true, nullptr);
  const int first = 0;
  const int second = 0;
  QVERIFY(!progress.total().has_value());
  progress.set(&first, 20);
  progress.set(&second, 60);
  QCOMPARE(progress.total().value(), 0.4);
  progress.set(&first, std::nullopt);
  QCOMPARE(progress.total().value(), 0.6);
  progress.set(&second, std::nullopt);
  QVERIFY(!progress.total().has_value());
}

QHOSTTY_TEST_MAIN(DesktopTest)
#include "tst_Desktop.moc"
