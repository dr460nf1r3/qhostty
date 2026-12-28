#include "ClipboardPreview.h"
#include "ConfigReader.h"
#include "ContainerRuntime.h"
#include "DesktopColors.h"
#include "DropText.h"
#include "FileDrop.h"
#include "FileLocation.h"
#include "GhosttyConfig.h"
#include "LauncherProgress.h"
#include "Places.h"
#include "QuickTerminal.h"
#include "ShortcutTranslation.h"
#include "TabColorRules.h"
#include "TabColorRulesDialog.h"
#include "TabTitle.h"
#include "TabTitleDialog.h"
#include "TestSupport.h"
#include "TextLimit.h"
#include "TextPatternsDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QLineEdit>
#include <QMimeData>
#include <QPalette>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QUrl>
#include <QtTest>

#include <cmath>
#include <cstdlib>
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
  void makesColorsReadable();
  void limitsTexts();
  void findsLocalPaths();
  void opensEditorsAtLine();
  void prefersUserFont();
  void usesKdeShortcuts();
  void findsLinkedFiles();
  void previewsClipboardText();
  void sumsLauncherProgress();
  void listsPlaces();
  void matchesTabColorRules();
  void editsTextPatterns();
  void formatsTabTitles();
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

void DesktopTest::makesColorsReadable() {
  constexpr float minimum = 4.5F;
  const QColor lightBackground(Qt::white);
  const QColor darkText(35, 38, 41);
  QCOMPARE(qRound(qhostty::contrastRatio(Qt::black, Qt::white)), 21);
  // The green and the orange of Breeze.
  for (const QColor& color : {QColor(39, 174, 96), QColor(246, 116, 0)}) {
    QVERIFY(qhostty::contrastRatio(color, lightBackground) < minimum);
    const QColor readable =
        qhostty::readableColor(color, lightBackground, darkText);
    QVERIFY(qhostty::contrastRatio(readable, lightBackground) >= minimum);
    // It is still the same color.
    QVERIFY(std::abs(readable.hslHue() - color.hslHue()) < 15);
    QVERIFY(readable.hslSaturationF() > 0.4F);
    // On a dark background, it does not change.
    QCOMPARE(qhostty::readableColor(color, QColor(20, 22, 24), Qt::white),
             color);
  }
}

void DesktopTest::limitsTexts() {
  const QString text = QStringLiteral("ab\U0001F600c");
  QCOMPARE(qhostty::limitedText(text, 5), text);
  QCOMPARE(qhostty::limitedText(text, 4), QStringLiteral("ab\U0001F600"));
  QCOMPARE(qhostty::limitedText(text, 3), QStringLiteral("ab"));
  QCOMPARE(qhostty::limitedText(text, 2), QStringLiteral("ab"));
  // A letter with an accent of its own.
  QCOMPARE(qhostty::limitedText(QStringLiteral("ae\u0301b"), 2),
           QStringLiteral("a"));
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
  QCOMPARE(qhostty::localFile(QStringLiteral("two words.txt"), root).path,
           words);

  QVERIFY(
      at(QStringLiteral("in src/b.cpp"), QStringLiteral("b.cpp")).isEmpty());
  QVERIFY(at(QStringLiteral("a src"), QStringLiteral(" ")).isEmpty());
  QVERIFY(qhostty::localFileAt(QStringLiteral("src"), -1, root).path.isEmpty());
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

void DesktopTest::findsLinkedFiles() {
  QTemporaryDir directory;
  const QString root = QFileInfo(directory.path()).canonicalFilePath();
  QVERIFY(QDir(root).mkpath(QStringLiteral("shots")));
  const QStringList names{
      QStringLiteral("a.png"), QStringLiteral("a 2026-12-24 at 10.00.png"),
      QStringLiteral("b (1).png"), QStringLiteral("c#d.png")};
  const auto path = [&root](const QString& name) {
    return root + QStringLiteral("/shots/") + name;
  };
  for (const QString& name : names) {
    QFile file(path(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
  }
  const auto linked = [&path](const QString& link, const QString& text,
                              const QString& marker) {
    return qhostty::linkedFile(link, text, text.indexOf(marker),
                               path(QStringLiteral(".")))
        .path;
  };

  // The names of ls -l, without a link.
  for (const QString& name : names) {
    const QString line = QStringLiteral("-rw-r--r-- 1 me me 9 Dec 24 ") + name;
    QCOMPARE(linked({}, line, name.last(5)), path(name));
    QCOMPARE(linked({}, path(name), name.last(5)), path(name));
  }
  // The output of Claude Code.
  for (const QString& name : names) {
    const QString line = QStringLiteral("● Read(%1)").arg(path(name));
    QCOMPARE(linked({}, line, QStringLiteral("shots")), path(name));
  }
  // The link ends at the space, and names another file or folder.
  const QString spaced = path(names[1]);
  QCOMPARE(linked(path({}), spaced, QStringLiteral("shots")), spaced);
  QCOMPARE(linked(path({}), QStringLiteral("cd ") + path({}),
                  QStringLiteral("shots")),
           root + QStringLiteral("/shots"));

  // ls --hyperlink.
  QUrl url = QUrl::fromLocalFile(spaced);
  const QString text = QStringLiteral("a.png");
  QCOMPARE(linked(url.toString(QUrl::FullyEncoded), text, text), spaced);
  url.setHost(QSysInfo::machineHostName());
  QCOMPARE(linked(url.toString(QUrl::FullyEncoded), text, text), spaced);
  url.setHost(QStringLiteral("other.invalid"));
  QVERIFY(qhostty::localFile(url.toString(QUrl::FullyEncoded), root)
              .path.isEmpty());

  // The message of a compiler is not a part of the file.
  QVERIFY(
      linked({}, QStringLiteral("a.png:1:2: error"), QStringLiteral("error"))
          .isEmpty());
}

void DesktopTest::opensEditorsAtLine() {
  const qhostty::FileLocation file{QStringLiteral("/a b.cpp"), 12, 3};
  QCOMPARE(qhostty::editorArguments(QStringLiteral("org.kde.kate"), file),
           (QStringList{QStringLiteral("--line"), QStringLiteral("12"),
                        QStringLiteral("--column"), QStringLiteral("3"),
                        file.path}));
  QCOMPARE(qhostty::editorArguments(QStringLiteral("org.kde.kdevelop"),
                                    {file.path, 12}),
           (QStringList{QStringLiteral("/a b.cpp:12:1")}));
  QVERIFY(!qhostty::editorArguments(QStringLiteral("org.gimp.GIMP"), file));
  QVERIFY(
      !qhostty::editorArguments(QStringLiteral("org.kde.kate"), {file.path}));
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
    QVERIFY(!ghostty_config_has_font_family(GhosttyConfig::load().handle()));
  }
  {
    const ConfigHome home("font-family = Mine\nfont-size = 9\n");
    QVERIFY(home.isValid());
    QCOMPARE(fontSize(GhosttyConfig::load(desktop)), 9.0F);
  }
}

void DesktopTest::usesKdeShortcuts() {
  struct Key {
    // The key codes of XKB.
    uint32_t code;
    int mods;
    const char* text = nullptr;
    char32_t unshifted = 0;
  };
  constexpr int ctrlShift = GHOSTTY_MODS_CTRL | GHOSTTY_MODS_SHIFT;
  constexpr Key ctrlEnter{36, GHOSTTY_MODS_CTRL};
  constexpr Key f11{95, GHOSTTY_MODS_NONE};
  constexpr Key resizeWithSuper{111, ctrlShift | GHOSTTY_MODS_SUPER};
  const auto isBound = [](const GhosttyConfig& config, const Key& pressed) {
    ghostty_input_key_s key = {};
    key.action = GHOSTTY_ACTION_PRESS;
    key.mods = static_cast<ghostty_input_mods_e>(pressed.mods);
    key.keycode = pressed.code;
    key.text = pressed.text;
    key.unshifted_codepoint = pressed.unshifted;
    return ghostty_config_key_is_binding(config.handle(), key);
  };
  {
    const ConfigHome home("");
    QVERIFY(home.isValid());
    const GhosttyConfig config = GhosttyConfig::load();
    QVERIFY(!isBound(config, ctrlEnter));
    QVERIFY(!isBound(config, resizeWithSuper));
    QVERIFY(isBound(config, f11));
    QVERIFY(isBound(config, {111, ctrlShift | GHOSTTY_MODS_ALT}));
    QVERIFY(isBound(config, {69, GHOSTTY_MODS_NONE}));
    QVERIFY(isBound(config, {69, GHOSTTY_MODS_SHIFT}));
    QVERIFY(isBound(config, {59, ctrlShift, "<", U','}));
    QVERIFY(isBound(config, {18, ctrlShift, "(", U'9'}));
    QVERIFY(isBound(config, {19, ctrlShift, ")", U'0'}));
  }
  {
    const ConfigHome home(
        "keybind = f11=unbind\nkeybind = ctrl+enter=toggle_fullscreen\n");
    QVERIFY(home.isValid());
    const GhosttyConfig config = GhosttyConfig::load();
    QVERIFY(!isBound(config, f11));
    QVERIFY(isBound(config, ctrlEnter));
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

void DesktopTest::listsPlaces() {
  QTemporaryFile file;
  QVERIFY(file.open());
  file.write(R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE xbel>
<xbel xmlns:kdepriv="http://www.kde.org/kdepriv" dbusName="kfilePlaces">
 <info><metadata owner="http://www.kde.org"><version>4</version></metadata></info>
 <bookmark href="file:///srv/Dokumente"><title>Documents</title>
  <info><metadata owner="http://www.kde.org"><ID>1</ID>
   <isSystemItem>true</isSystemItem></metadata></info></bookmark>
 <bookmark href="file:///srv/a%20b"><title>Work &amp; more</title></bookmark>
 <bookmark href="file:///srv/hidden"><title>Hidden</title>
  <info><metadata owner="http://www.kde.org"><IsHidden>true</IsHidden></metadata></info>
 </bookmark>
 <bookmark href="trash:/"><title>Trash</title></bookmark>
 <bookmark href="sftp://me@host:2222/var/www"><title>Web</title></bookmark>
 <bookmark href="sftp://-oProxyCommand=id/x"><title>Bad</title></bookmark>
</xbel>)");
  file.close();

  const QList<qhostty::Preset> places = qhostty::placePresets(file.fileName());
  QCOMPARE(places.size(), 3);
  QCOMPARE(places.at(0).name, QStringLiteral("Dokumente"));
  QCOMPARE(places.at(1).name, QStringLiteral("Work & more"));
  QCOMPARE(places.at(1).directory, QStringLiteral("/srv/a b"));
  QVERIFY(places.at(1).command.isEmpty());
  QVERIFY(places.at(2).command.startsWith(
      QStringLiteral("ssh -p 2222 -l me -t -- host ")));
  QVERIFY(places.at(2).command.contains(QStringLiteral("/var/www")));
  QVERIFY(qhostty::placePresets(QStringLiteral("/none")).isEmpty());
}

void DesktopTest::formatsTabTitles() {
  const QString home = QDir::homePath();
  const qhostty::TabPlace local = {{},
                                   home + QStringLiteral("/work/app"),
                                   false,
                                   QStringLiteral("ada"),
                                   QStringLiteral("vim")};
  qhostty::TabPlace server = local;
  server.host = QStringLiteral("prod");
  const QString title = QStringLiteral("notes");

  QVERIFY(qhostty::TabTitleFormat{}.isEmpty());
  QCOMPARE(qhostty::TabTitleFormat{}.format(local, title), QString());
  const qhostty::TabTitleFormat format{QStringLiteral("%d: %n (%w)"),
                                       QStringLiteral("%u@%h %D 100%% %x %")};
  QCOMPARE(format.format(local, title), QStringLiteral("app: vim (notes)"));
  QCOMPARE(format.format(server, title),
           QStringLiteral("ada@prod ~/work/app 100% %x %"));
  // Text from a program is not a format.
  QCOMPARE(format.format(local, QStringLiteral("%n")),
           QStringLiteral("app: vim (%n)"));
  const qhostty::TabTitleFormat folder{QStringLiteral("%d"), {}};
  QCOMPARE(folder.format({{}, home}, title), QStringLiteral("~"));
  QCOMPARE(folder.format({{}, QStringLiteral("/")}, title),
           QStringLiteral("/"));

  qhostty::TabTitleDialog dialog(format);
  QCOMPARE(dialog.format(), format);
  dialog.findChild<QLineEdit*>(QStringLiteral("qhostty-tab-title-local"))
      ->setText(QStringLiteral(" %n "));
  QCOMPARE(dialog.format().local, QStringLiteral("%n"));

  QTemporaryDir directory;
  QSettings settings(directory.filePath(QStringLiteral("test.conf")),
                     QSettings::IniFormat);
  QVERIFY(format.save(settings));
  QCOMPARE(qhostty::TabTitleFormat::load(settings), format);
}

void DesktopTest::editsTextPatterns() {
  const auto clear =
      qScopeGuard([] { static_cast<void>(qhostty::saveTextPatterns({})); });
  const QList<qhostty::TextPattern> patterns{
      {QStringLiteral("Ticket"), QStringLiteral(R"([A-Z]+-\d+)")},
      {QStringLiteral("Number"), QStringLiteral(R"(#(\d+))")}};
  QVERIFY(qhostty::saveTextPatterns(patterns));
  qhostty::TextPatternsDialog dialog(qhostty::loadTextPatterns());
  QCOMPARE(dialog.patterns(), patterns);

  auto* table = dialog.findChild<QTableWidget*>();
  const auto* accept =
      dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
  dialog.findChild<QPushButton*>(QStringLiteral("qhostty-text-patterns-add"))
      ->click();
  QCOMPARE(table->rowCount(), 3);
  // An empty pattern is left out, and a wrong one is an error.
  QCOMPARE(dialog.patterns(), patterns);
  auto* field = qobject_cast<QLineEdit*>(table->cellWidget(2, 1));
  field->setText(QStringLiteral("("));
  QVERIFY(!accept->isEnabled());
  field->setText(QStringLiteral("()"));
  QVERIFY(accept->isEnabled());
}

void DesktopTest::matchesTabColorRules() {
  using qhostty::TabColorRole;
  using qhostty::TabColorRule;
  using Kind = TabColorRule::Kind;
  const auto matches = [](Kind kind, const char* pattern,
                          const qhostty::TabPlace& place) {
    return TabColorRule{kind, QString::fromLatin1(pattern),
                        TabColorRole::Accent}
        .matches(place);
  };
  const qhostty::TabPlace server = {QStringLiteral("Prod-1"),
                                    QStringLiteral("/srv"), false};
  QVERIFY(matches(Kind::Host, "prod-*", server));
  QVERIFY(!matches(Kind::Host, "prod", server));
  QVERIFY(!matches(Kind::Host, "", server));
  QVERIFY(!matches(Kind::Folder, "/srv", server));

  const qhostty::TabPlace local = {
      {}, QDir::homePath() + QStringLiteral("/work/a/b"), true};
  QVERIFY(matches(Kind::Folder, "~/work/", local));
  QVERIFY(matches(Kind::Folder, "~/w*", local));
  QVERIFY(matches(Kind::Folder, "/", local));
  QVERIFY(!matches(Kind::Folder, "~/wor", local));
  QVERIFY(!matches(Kind::Host, "*", local));
  QVERIFY(matches(Kind::Root, "", local));

  qhostty::TabPlace container = local;
  QVERIFY(!matches(Kind::Container, "*", container));
  container.container = qhostty::Container{
      QStringLiteral("fedora-41"), qhostty::containerRuntimes().constFirst()};
  QVERIFY(matches(Kind::Container, "fedora*", container));
  QVERIFY(!matches(Kind::Container, "debian*", container));

  // The dialog keeps the rules and their order.
  const QList<TabColorRule> rules = {
      {Kind::Root, {}, TabColorRole::Accent},
      {Kind::Host, QStringLiteral("a"), TabColorRole::Accent}};
  qhostty::TabColorRulesDialog dialog(rules);
  QCOMPARE(dialog.rules(), rules);

  // The field that the user types in keeps the focus and selects its row.
  dialog.show();
  dialog.activateWindow();
  QVERIFY(QTest::qWaitForWindowActive(&dialog));
  const auto* table = dialog.findChild<QTableWidget*>();
  auto* pattern = qobject_cast<QLineEdit*>(table->cellWidget(1, 1));
  pattern->setFocus();
  QCOMPARE(QApplication::focusWidget(), pattern);
  QCOMPARE(table->currentRow(), 1);
  QTest::keyClicks(QApplication::focusWidget(), QStringLiteral("b"));
  QCOMPARE(dialog.rules().constLast().pattern, QStringLiteral("ab"));
}

QHOSTTY_TEST_MAIN(DesktopTest)
#include "tst_Desktop.moc"
