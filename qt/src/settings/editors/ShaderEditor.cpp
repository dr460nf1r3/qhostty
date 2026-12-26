#include "settings/editors/ShaderEditor.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <utility>

namespace qhostty {

namespace {

// Only a choice in the open list counts. The wheel and the arrow keys would
// download each shader on the way.
class ShaderBox final : public QComboBox {
 public:
  using QComboBox::QComboBox;

 protected:
  void wheelEvent(QWheelEvent* event) override { event->ignore(); }

  void keyPressEvent(QKeyEvent* event) override {
    if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
      showPopup();
      return;
    }
    QComboBox::keyPressEvent(event);
  }
};

const QString homePrefix = QStringLiteral("~/");

QString withoutHome(const QString& path) {
  const QString home = QDir::homePath() + u'/';
  return path.startsWith(home) ? homePrefix + path.sliced(home.size()) : path;
}

QString withHome(const QString& path) {
  return path.startsWith(homePrefix)
             ? QDir::home().filePath(path.sliced(homePrefix.size()))
             : path;
}

}  // namespace

ShaderRow::ShaderRow(const ShaderCollection& collection,
                     const QString& value,
                     QWidget* parent)
    : QWidget(parent),
      m_collection(collection),
      m_value(value),
      m_combo(new ShaderBox(this)),
      m_browse(new QToolButton(this)),
      m_message(new QLabel(this)) {
  setFocusProxy(m_combo);
  m_combo->setEditable(true);
  m_combo->setInsertPolicy(QComboBox::NoInsert);
  m_combo->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  // It would complete the start of a path to the name of a shader.
  m_combo->setCompleter(nullptr);
  for (const Shader& shader : m_collection.shaders) {
    m_combo->addItem(shader.name);
  }
  m_combo->setCurrentIndex(-1);
  m_combo->setEditText(m_value);
  m_combo->lineEdit()->setPlaceholderText(
      tr("Choose a shader or enter a path"));

  m_browse->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
  m_browse->setText(QStringLiteral("…"));
  m_browse->setToolTip(tr("Choose a file"));
  auto* remove = new QToolButton(this);
  remove->setIcon(QIcon::fromTheme(QStringLiteral("list-remove")));
  remove->setText(QStringLiteral("−"));
  remove->setToolTip(tr("Remove this shader"));
  m_message->setTextFormat(Qt::PlainText);
  m_message->setWordWrap(true);
  m_message->hide();

  auto* layout = new QGridLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_combo, 0, 0);
  layout->addWidget(m_browse, 0, 1);
  layout->addWidget(remove, 0, 2);
  layout->addWidget(m_message, 1, 0, 1, 3);
  layout->setColumnStretch(0, 1);

  connect(m_combo->lineEdit(), &QLineEdit::textEdited, this,
          [this](const QString& text) {
            showMessage(QString());
            m_value = text.trimmed();
            emit changed();
          });
  connect(m_combo, &QComboBox::activated, this, [this](int index) {
    if (index >= 0 && index < m_collection.shaders.size()) {
      choose(m_collection.shaders.at(index));
    }
  });
  connect(m_browse, &QToolButton::clicked, this, &ShaderRow::chooseFile);
  connect(remove, &QToolButton::clicked, this, &ShaderRow::removeRequested);
}

void ShaderRow::choose(const Shader& shader) {
  const QString path = shaderPath(shader);
  // The user can have changed the file.
  if (QFileInfo::exists(path)) {
    setPath(path);
    return;
  }
  setBusy(true);
  showMessage(tr("Downloading %1…").arg(shader.name));
  auto* download =
      new ShaderDownload(m_collection.source.resolved(QUrl(shader.file)),
                         shader.sha256, path, this);
  connect(download, &ShaderDownload::finished, this, [this, download, path] {
    download->deleteLater();
    setBusy(false);
    setPath(path);
  });
  connect(download, &ShaderDownload::failed, this,
          [this, download, name = shader.name](const QString& error) {
            download->deleteLater();
            setBusy(false);
            m_combo->setCurrentIndex(-1);
            m_combo->setEditText(m_value);
            showMessage(tr("Could not download %1: %2").arg(name, error));
          });
}

void ShaderRow::chooseFile() {
  auto* dialog = new QFileDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setFileMode(QFileDialog::ExistingFile);
  dialog->setNameFilters(
      {tr("Shaders (%1)").arg(QStringLiteral("*.glsl *.frag *.fs")),
       tr("All files (%1)").arg(QStringLiteral("*"))});
  if (!m_value.isEmpty()) {
    dialog->selectFile(withHome(m_value));
  }
  connect(dialog, &QFileDialog::fileSelected, this, &ShaderRow::setPath);
  dialog->open();
}

void ShaderRow::setPath(const QString& path) {
  m_value = withoutHome(path);
  m_combo->setCurrentIndex(-1);
  m_combo->setEditText(m_value);
  showMessage(QString());
  emit changed();
}

void ShaderRow::setBusy(bool busy) {
  // A disabled list gives the focus to the next button.
  if (busy) {
    m_hadFocus = m_combo->hasFocus();
  }
  m_combo->setEnabled(!busy);
  m_browse->setEnabled(!busy);
  if (!busy && m_hadFocus) {
    m_combo->setFocus();
  }
}

void ShaderRow::showMessage(const QString& message) {
  m_message->setText(message);
  m_message->setVisible(!message.isEmpty());
}

ShaderEditor::ShaderEditor(QWidget* parent, ShaderCollection collection)
    : ValueEditor(parent),
      m_collection(std::move(collection)),
      m_layout(new QVBoxLayout()) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addLayout(m_layout);
  auto* add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")),
                              tr("Add Shader"), this);
  add->setToolTip(tr("The shaders run in this order"));
  layout->addWidget(add, 0, Qt::AlignLeft);
  auto* source = new QLabel(
      tr("The shaders in the list are from <a href=\"%1\">ghostty-shaders</a>. "
         "When you choose one, it is downloaded from GitHub. Each shader has "
         "its own license.")
          .arg(m_collection.repository.toString()),
      this);
  source->setWordWrap(true);
  source->setOpenExternalLinks(true);
  source->setForegroundRole(QPalette::PlaceholderText);
  layout->addWidget(source);
  connect(add, &QPushButton::clicked, this,
          [this] { addRow(QString())->setFocus(); });
}

ShaderRow* ShaderEditor::addRow(const QString& value) {
  auto* row = new ShaderRow(m_collection, value, this);
  m_layout->addWidget(row);
  m_rows.append(row);
  connect(row, &ShaderRow::changed, this, &ValueEditor::changed);
  connect(row, &ShaderRow::removeRequested, this, [this, row] {
    m_rows.removeOne(row);
    row->hide();
    row->deleteLater();
    if (m_rows.isEmpty()) {
      addRow(QString());
    }
    emit changed();
  });
  return row;
}

QStringList ShaderEditor::values() const {
  QStringList result = m_cleared;
  for (const ShaderRow* row : m_rows) {
    // An empty line would clear the shaders before it.
    if (!row->value().isEmpty()) {
      result.append(row->value());
    }
  }
  return result;
}

void ShaderEditor::setValues(const QStringList& values) {
  for (ShaderRow* row : std::as_const(m_rows)) {
    row->hide();
    row->deleteLater();
  }
  m_rows.clear();
  const qsizetype start = values.lastIndexOf(QString()) + 1;
  m_cleared = values.first(start);
  for (const QString& value : values.sliced(start)) {
    addRow(value);
  }
  if (m_rows.isEmpty()) {
    addRow(QString());
  }
}

}  // namespace qhostty
