#include "TestSupport.h"
#include "settings/ConfigSchema.h"
#include "settings/ConfigStore.h"
#include "settings/OptionEditor.h"
#include "settings/SettingsWindow.h"
#include "settings/editors/ValueEditor.h"

#include <QApplication>
#include <QComboBox>
#include <QFontDatabase>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QToolButton>
#include <QtTest>

#include <ghostty.h>

#include <algorithm>
#include <memory>

using qhostty::ConfigOption;
using qhostty::ConfigStore;
using qhostty::OptionKind;

class SettingsTest final : public QObject {
  Q_OBJECT

 private slots:
  void init();
  void savesChanges();
  void keepsUnreadableFiles();
  void keepsChangesOfOthers();
  void refusesInvalidValues();
  void keepsValues_data();
  void keepsValues();
  void offersFontStyles();
  void closesWithEscape();
  void fitsIntoWindow();
  void searchesAllPages();

 private:
  void write(const QByteArray& content) const;
  [[nodiscard]] QByteArray content() const;

  std::unique_ptr<QTemporaryDir> m_directory;
  QString m_path;
};

void SettingsTest::init() {
  m_directory = std::make_unique<QTemporaryDir>();
  QVERIFY(m_directory->isValid());
  m_path = m_directory->filePath(QStringLiteral("config"));
}

void SettingsTest::write(const QByteArray& content) const {
  QFile file(m_path);
  QVERIFY(file.open(QIODevice::WriteOnly));
  QCOMPARE(file.write(content), content.size());
}

QByteArray SettingsTest::content() const {
  QFile file(m_path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void SettingsTest::savesChanges() {
  ConfigStore store(m_path);
  // A missing file is not an error.
  QVERIFY(store.load());
  QVERIFY2(store.save({{QStringLiteral("font-size"),
                        QStringList{QStringLiteral("14")}}}),
           qPrintable(store.errorString()));
  QCOMPARE(content(), QByteArray("font-size = 14\n"));
  QVERIFY(store.save({{QStringLiteral("font-size"), std::nullopt}}));
  QCOMPARE(content(), QByteArray());
}

void SettingsTest::keepsUnreadableFiles() {
  const QByteArray latin1 =
      "# Gr\xfc\xdf"
      "e\nfont-size = 12\n";
  write(latin1);
  ConfigStore store(m_path);
  QVERIFY(!store.load());
  QVERIFY(!store.errorString().isEmpty());
  QVERIFY(!store.save(
      {{QStringLiteral("font-size"), QStringList{QStringLiteral("14")}}}));
  QCOMPARE(content(), latin1);
}

void SettingsTest::keepsChangesOfOthers() {
  write("font-size = 12\n");
  ConfigStore store(m_path);
  QVERIFY(store.load());

  // Changes to other keys stay.
  write("font-size = 12\nbackground = #000000\n");
  QVERIFY(store.save(
      {{QStringLiteral("font-size"), QStringList{QStringLiteral("14")}}}));
  QCOMPARE(content(), QByteArray("font-size = 14\nbackground = #000000\n"));

  // A change to the same key is a conflict.
  write("font-size = 20\n");
  QVERIFY(!store.save(
      {{QStringLiteral("font-size"), QStringList{QStringLiteral("16")}}}));
  QCOMPARE(content(), QByteArray("font-size = 20\n"));
}

void SettingsTest::refusesInvalidValues() {
  write("font-size = 12\n");
  ConfigStore store(m_path);
  QVERIFY(store.load());
  QVERIFY(!store.save(
      {{QStringLiteral("font-size"), QStringList{QStringLiteral("large")}}}));
  QCOMPARE(store.diagnostics().size(), 1);
  QCOMPARE(store.diagnostics().constFirst().key, QStringLiteral("font-size"));
  QCOMPARE(content(), QByteArray("font-size = 12\n"));
}

void SettingsTest::keepsValues_data() {
  QTest::addColumn<OptionKind>("kind");
  QTest::addColumn<bool>("repeatable");
  QTest::addColumn<bool>("optional");
  QTest::addColumn<double>("maximum");
  QTest::addColumn<QStringList>("values");

  QTest::newRow("large int")
      << OptionKind::Int << false << false << 1e19
      << QStringList{QStringLiteral("18446744073709551615")};
  QTest::newRow("unset bool")
      << OptionKind::Bool << false << true << 0.0 << QStringList();
  QTest::newRow("cleared keybinds")
      << OptionKind::Keybind << true << false << 0.0
      << QStringList{QString(), QStringLiteral("ctrl+==reset_font_size")};
  QTest::newRow("palette") << OptionKind::Palette << true << false << 0.0
                           << QStringList{QStringLiteral("\"2=#00ff00\""),
                                          QStringLiteral("1=#ff0000")};
  QTest::newRow("lines") << OptionKind::Text << true << false << 0.0
                         << QStringList{QString(), QStringLiteral("a=b")};
}

void SettingsTest::keepsValues() {
  QFETCH(const OptionKind, kind);
  QFETCH(const bool, repeatable);
  QFETCH(const bool, optional);
  QFETCH(const double, maximum);
  QFETCH(const QStringList, values);

  ConfigOption option;
  option.kind = kind;
  option.repeatable = repeatable;
  option.optional = optional;
  option.minimum = 0;
  option.maximum = maximum;
  const std::unique_ptr<qhostty::ValueEditor> editor(
      qhostty::createValueEditor(option, nullptr));
  QSignalSpy changed(editor.get(), &qhostty::ValueEditor::changed);
  editor->setValues(values);
  QCOMPARE(editor->values(), values);
  QCOMPARE(changed.size(), 0);
}

void SettingsTest::offersFontStyles() {
  const QStringList families =
      QFontDatabase::families(QFontDatabase::WritingSystem::Latin);
  const auto family =
      std::find_if(families.cbegin(), families.cend(), [](const QString& name) {
        return QFontDatabase::styles(name).contains(QStringLiteral("Bold"));
      });
  if (family == families.cend()) {
    QSKIP("No font with a bold style");
  }
  ConfigOption option;
  option.key = QStringLiteral("font-style");
  const std::unique_ptr<qhostty::ValueEditor> editor(
      qhostty::createValueEditor(option, nullptr));
  const auto* combo = editor->findChild<QComboBox*>();
  QVERIFY(combo != nullptr);
  editor->setValues({QStringLiteral("Bold")});
  QSignalSpy changes(editor.get(), &qhostty::ValueEditor::changed);
  QCOMPARE(combo->findData(QStringLiteral("Bold")), -1);

  // The value stays when the family changes.
  editor->setReference({*family});
  QCOMPARE(combo->currentData().toString(), QStringLiteral("Bold"));
  QCOMPARE(editor->values(), QStringList{QStringLiteral("Bold")});
  editor->setReference({});
  QCOMPARE(editor->values(), QStringList{QStringLiteral("Bold")});
  QCOMPARE(changes.size(), 0);

  editor->setValues({QStringLiteral("default")});
  QCOMPARE(combo->currentIndex(), 0);
  QCOMPARE(editor->values(), QStringList{QStringLiteral("default")});
}

void SettingsTest::closesWithEscape() {
  const ConfigHome home("");
  QVERIFY(home.isValid());
  qhostty::SettingsWindow window([] {});
  window.show();
  QVERIFY(QTest::qWaitForWindowActive(&window));
  QTest::keyClick(&window, Qt::Key_Escape);
  QVERIFY(window.isHidden());
}

void SettingsTest::fitsIntoWindow() {
  const ConfigHome home("");
  QVERIFY(home.isValid());
  qhostty::SettingsWindow window([] {});
  window.show();
  auto* list = window.findChild<QListWidget*>();
  const auto* scroll = window.findChild<QScrollArea*>();
  QVERIFY(list->count() > 1);
  for (int row = 0; row < list->count(); ++row) {
    list->setCurrentRow(row);
    const auto toggles = window.findChildren<QToolButton*>();
    for (QToolButton* toggle : toggles) {
      if (toggle->isVisible() && toggle->arrowType() == Qt::RightArrow) {
        toggle->click();
      }
    }
    QVERIFY2(scroll->widget()->minimumSizeHint().width() <=
                 scroll->viewport()->width(),
             qPrintable(list->item(row)->text()));
  }
}

void SettingsTest::searchesAllPages() {
  const ConfigHome home("");
  QVERIFY(home.isValid());
  qhostty::SettingsWindow window([] {});
  window.show();
  const auto shownOptions = [&window] {
    QStringList keys;
    const auto editors = window.findChildren<qhostty::OptionEditor*>();
    for (const qhostty::OptionEditor* editor : editors) {
      if (editor->isVisible()) {
        keys.append(editor->option().key);
      }
    }
    return keys;
  };
  QVERIFY(shownOptions().contains(QStringLiteral("font-size")));
  QVERIFY(!shownOptions().contains(QStringLiteral("cursor-style")));

  auto* search = window.findChild<QLineEdit*>();
  search->setText(QStringLiteral("cursor-style-blink"));
  QVERIFY(shownOptions().contains(QStringLiteral("cursor-style-blink")));
  QVERIFY(!shownOptions().contains(QStringLiteral("font-size")));
  search->clear();
  QVERIFY(shownOptions().contains(QStringLiteral("font-size")));
}

int main(int argc, char** argv) {
  QApplication application(argc, argv);
  if (ghostty_init(static_cast<uintptr_t>(argc), argv) != GHOSTTY_SUCCESS) {
    return 1;
  }
  SettingsTest test;
  return QTest::qExec(&test, argc, argv);
}

#include "tst_Settings.moc"
