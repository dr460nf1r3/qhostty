#include "TestSupport.h"
#include "settings/ConfigSchema.h"
#include "settings/ConfigStore.h"
#include "settings/OptionEditor.h"
#include "settings/SettingsWindow.h"
#include "settings/Shaders.h"
#include "settings/editors/ShaderEditor.h"
#include "settings/editors/ValueEditor.h"

#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QTcpServer>
#include <QTcpSocket>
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
  void listsShaders();
  void downloadsShaders();
  void editsShaderPaths();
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

void SettingsTest::listsShaders() {
  const auto collection = qhostty::ShaderCollection::bundled();
  QVERIFY(collection.repository.isValid());
  QCOMPARE(collection.source.scheme(), QStringLiteral("https"));
  QVERIFY(!collection.shaders.isEmpty());
  static const QRegularExpression safeName(QStringLiteral(R"(\A[\w.-]+\z)"));
  constexpr qsizetype checksumSize = 32;
  for (const qhostty::Shader& shader : collection.shaders) {
    QVERIFY2(safeName.match(shader.name).hasMatch(), qPrintable(shader.name));
    QVERIFY2(safeName.match(shader.file).hasMatch(), qPrintable(shader.file));
    QCOMPARE(shader.sha256.size(), checksumSize);
  }
}

void SettingsTest::downloadsShaders() {
  const ConfigHome home("");
  QVERIFY(home.isValid());
  const QByteArray body = "void mainImage(out vec4 c, in vec2 p) {}\n";
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost));
  int requests = 0;
  connect(&server, &QTcpServer::newConnection, &server, [&] {
    QTcpSocket* socket = server.nextPendingConnection();
    connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
      ++requests;
      const bool found =
          socket->readAll().startsWith("GET /base/good.glsl ") || requests == 2;
      socket->write((found ? "HTTP/1.1 200 OK" : "HTTP/1.1 404 Not Found") +
                    QByteArray("\r\nConnection: close\r\nContent-Length: ") +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
      socket->disconnectFromHost();
    });
  });
  qhostty::ShaderCollection collection;
  collection.source = QUrl(
      QStringLiteral("http://127.0.0.1:%1/base/").arg(server.serverPort()));
  const QByteArray sum =
      QCryptographicHash::hash(body, QCryptographicHash::Sha256);
  collection.shaders = {
      {QStringLiteral("good"), QStringLiteral("good.glsl"), sum},
      {QStringLiteral("changed"), QStringLiteral("changed.glsl"),
       QByteArray(sum.size(), 'x')},
      {QStringLiteral("missing"), QStringLiteral("missing.glsl"), sum}};
  qhostty::ShaderEditor editor(nullptr, collection);
  const QStringList before = {QStringLiteral("~/own.glsl")};
  editor.setValues(before);
  editor.show();
  auto* combo = editor.findChild<QComboBox*>();
  QVERIFY(combo != nullptr);
  QCOMPARE(combo->count(), 3);
  QCOMPARE(combo->currentText(), before.constFirst());
  QSignalSpy changes(&editor, &qhostty::ValueEditor::changed);
  // As a click in the list.
  const auto choose = [combo](int index) {
    combo->setCurrentIndex(index);
    emit combo->activated(index);
  };

  choose(0);
  QVERIFY(!combo->isEnabled());
  QCOMPARE(editor.values(), before);
  QTRY_COMPARE(changes.size(), 1);
  const QString path = qhostty::shaderPath(collection.shaders.constFirst());
  QCOMPARE(editor.values(), QStringList{path});
  QCOMPARE(combo->currentText(), path);
  QVERIFY(combo->isEnabled());
  QFile file(path);
  QVERIFY(file.open(QIODevice::ReadOnly));
  QCOMPARE(file.readAll(), body);
  file.close();

  // A failed download keeps the shader and says why.
  for (const int index : {1, 2}) {
    choose(index);
    QTRY_VERIFY(combo->isEnabled());
    QCOMPARE(editor.values(), QStringList{path});
    QCOMPARE(combo->currentText(), path);
    QVERIFY(!QFile::exists(qhostty::shaderPath(collection.shaders.at(index))));
    const QList<QLabel*> labels = editor.findChildren<QLabel*>();
    QVERIFY(
        std::any_of(labels.cbegin(), labels.cend(), [](const QLabel* label) {
          return label->isVisible() &&
                 label->text().startsWith(QStringLiteral("Could not download"));
        }));
  }
  QCOMPARE(requests, 3);

  // A file that the user changed stays.
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("mine");
  file.close();
  editor.setValues({});
  combo = editor.findChildren<QComboBox*>().constLast();
  emit combo->activated(0);
  QCOMPARE(editor.values(), QStringList{path});
  QCOMPARE(requests, 3);
  QVERIFY(file.open(QIODevice::ReadOnly));
  QCOMPARE(file.readAll(), QByteArray("mine"));
}

void SettingsTest::editsShaderPaths() {
  ConfigOption option;
  option.key = QStringLiteral("custom-shader");
  option.repeatable = true;
  const std::unique_ptr<qhostty::ValueEditor> editor(
      qhostty::createValueEditor(option, nullptr));
  const QStringList values = {QStringLiteral("a.glsl"), QString(),
                              QStringLiteral("?b.glsl"),
                              QStringLiteral("~/c d.glsl")};
  QSignalSpy changes(editor.get(), &qhostty::ValueEditor::changed);
  editor->setValues(values);
  QCOMPARE(editor->values(), values);
  QCOMPARE(changes.size(), 0);

  // A new row changes nothing until it has a path.
  editor->show();
  QPushButton* add = nullptr;
  for (auto* button : editor->findChildren<QPushButton*>()) {
    add = button->text().contains(QStringLiteral("Add Shader")) ? button : add;
  }
  QVERIFY(add != nullptr);
  add->click();
  QCOMPARE(editor->values(), values);
  auto* box = editor->findChildren<QComboBox*>().constLast();
  QTest::keyClicks(box->lineEdit(), QStringLiteral("crt"));
  QCOMPARE(editor->values(), values + QStringList{QStringLiteral("crt")});
  box->lineEdit()->selectAll();
  QTest::keyClicks(box->lineEdit(), QStringLiteral(" /x.glsl "));
  QCOMPARE(editor->values(), values + QStringList{QStringLiteral("/x.glsl")});

  // The wheel would download a shader.
  const QPointF center = box->rect().center();
  QWheelEvent wheel(center, box->mapToGlobal(center), {}, {0, -120},
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(box, &wheel);
  QCOMPARE(box->currentText().trimmed(), QStringLiteral("/x.glsl"));

  editor->setValues({});
  QCOMPARE(editor->values(), QStringList());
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
