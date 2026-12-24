#include "settings/SettingsWindow.h"

#include "settings/ConfigSchema.h"
#include "settings/OptionEditor.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDebug>
#include <QDialogButtonBox>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace qhostty {
namespace {

// The titles in hints.json, for translation.
[[maybe_unused]] constexpr const char* categoryTitles[] = {
    QT_TRANSLATE_NOOP("SettingsCategory", "Fonts"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Colors and Theme"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Cursor"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Window"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Keyboard and Mouse"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Clipboard"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Shell and Commands"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Bell and Notifications"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Quick Terminal"),
    QT_TRANSLATE_NOOP("SettingsCategory", "System"),
    QT_TRANSLATE_NOOP("SettingsCategory", "Other"),
};

const QString otherCategory = QStringLiteral("other");

constexpr QLatin1StringView fontFamilyKey("font-family");
constexpr QLatin1StringView fontStyleKey("font-style");
constexpr QLatin1StringView fontSuffixes[] = {
    QLatin1StringView(""), QLatin1StringView("-bold"),
    QLatin1StringView("-italic"), QLatin1StringView("-bold-italic")};
constexpr QLatin1StringView cursorStyleKey("cursor-style");
constexpr QLatin1StringView cursorBlinkKey("cursor-style-blink");
constexpr QLatin1StringView shellFeaturesKey("shell-integration-features");
// Shows a bar at the prompt, whatever cursor-style is.
constexpr QLatin1StringView promptCursorFeature("cursor");

constexpr QSize defaultSize = {980, 700};
constexpr int categoryWidth = 260;

QJsonObject loadHints() {
  QFile file(QStringLiteral(":/settings/hints.json"));
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Cannot open the settings hints:" << file.errorString();
    return {};
  }
  QJsonParseError error;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &error);
  if (error.error != QJsonParseError::NoError) {
    qWarning() << "Cannot read the settings hints:" << error.errorString();
  }
  return document.object();
}

QStringList toStrings(const QJsonValue& array) {
  QStringList result;
  const QJsonArray values = array.toArray();
  for (const QJsonValue& value : values) {
    result.append(value.toString());
  }
  return result;
}

}  // namespace

SettingsWindow::SettingsWindow(std::function<void()> reload,
                               const QString& desktopFont,
                               QWidget* parent)
    : QWidget(parent, Qt::Window),
      m_reload(std::move(reload)),
      m_desktopFont(desktopFont),
      m_store(ConfigStore::defaultPath()) {
  // [*] shows that there are unsaved changes.
  setWindowTitle(tr("Settings") + QStringLiteral("[*]"));
  setObjectName(QStringLiteral("qhostty-settings"));
  setAttribute(Qt::WA_DeleteOnClose);
  resize(defaultSize);

  auto* layout = new QVBoxLayout(this);
  m_search = new QLineEdit(this);
  m_search->setPlaceholderText(tr("Search settings"));
  m_search->setClearButtonEnabled(true);
  layout->addWidget(m_search);

  auto* splitter = new QSplitter(this);
  m_categoryList = new QListWidget(splitter);
  m_categoryList->setMaximumWidth(categoryWidth);
  m_scroll = new QScrollArea(splitter);
  m_scroll->setWidgetResizable(true);
  m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_scroll->setFrameShape(QFrame::NoFrame);
  auto* page = new QWidget(m_scroll);
  m_rows = new QVBoxLayout(page);
  m_rows->setContentsMargins(12, 0, 12, 0);
  m_scroll->setWidget(page);
  splitter->setStretchFactor(1, 1);
  layout->addWidget(splitter, 1);

  auto* bottom = new QHBoxLayout();
  m_status = new QLabel(this);
  m_status->setWordWrap(true);
  bottom->addWidget(m_status, 1);
  m_buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel,
      this);
  bottom->addWidget(m_buttons);
  layout->addLayout(bottom);

  connect(m_buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked,
          this, &SettingsWindow::apply);
  connect(m_buttons, &QDialogButtonBox::accepted, this, [this] {
    if (apply()) {
      close();
    }
  });
  connect(m_buttons, &QDialogButtonBox::rejected, this, &QWidget::close);
  connect(m_search, &QLineEdit::textChanged, this, &SettingsWindow::filter);
  connect(m_categoryList, &QListWidget::currentRowChanged, this,
          &SettingsWindow::filter);

  buildCategories();
  buildEditors();
  updateButtons();
  loadValues();
}

void SettingsWindow::buildCategories() {
  const QJsonObject hints = loadHints();
  m_hidden = toStrings(hints.value(QStringLiteral("hidden")));
  const QJsonArray categories =
      hints.value(QStringLiteral("categories")).toArray();
  for (const QJsonValue& value : categories) {
    const QJsonObject object = value.toObject();
    m_categories.append({object.value(QStringLiteral("id")).toString(),
                         object.value(QStringLiteral("title")).toString(),
                         object.value(QStringLiteral("icon")).toString(),
                         toStrings(object.value(QStringLiteral("prefixes")))});
  }
  m_categories.append({otherCategory,
                       QStringLiteral("Other"),
                       QStringLiteral("preferences-other"),
                       {}});

  for (const Category& category : m_categories) {
    auto* item = new QListWidgetItem(
        QIcon::fromTheme(category.icon),
        QCoreApplication::translate("SettingsCategory",
                                    category.title.toUtf8().constData()),
        m_categoryList);
    item->setData(Qt::UserRole, category.id);
  }
}

QString SettingsWindow::categoryOf(const QString& key) const {
  // The longest matching prefix wins, so "cursor-color" can go to colors
  // while the other "cursor-" options go to the cursor page.
  QString result = otherCategory;
  qsizetype longest = 0;
  for (const Category& category : m_categories) {
    for (const QString& prefix : category.prefixes) {
      if (key.startsWith(prefix) && prefix.size() > longest) {
        result = category.id;
        longest = prefix.size();
      }
    }
  }
  return result;
}

void SettingsWindow::buildEditors() {
  const QList<ConfigOption> options = loadConfigSchema();
  for (const ConfigOption& option : options) {
    if (std::any_of(m_hidden.cbegin(), m_hidden.cend(),
                    [&option](const QString& prefix) {
                      return option.key.startsWith(prefix);
                    })) {
      continue;
    }
    auto* editor = new OptionEditor(option, m_scroll->widget());
    editor->setEnabled(false);
    m_rows->addWidget(editor);
    m_editors.insert(option.key, editor);
    m_editorCategory.insert(option.key, categoryOf(option.key));
    connect(editor, &OptionEditor::edited, this, [this, key = option.key] {
      m_edited.insert(key);
      updateButtons();
    });
  }
  m_rows->addStretch();
  connectFonts();
  connectCursor();
  m_categoryList->setCurrentRow(0);
}

void SettingsWindow::connectFonts() {
  for (const QLatin1StringView suffix : fontSuffixes) {
    if (const OptionEditor* family = m_editors.value(fontFamilyKey + suffix)) {
      connect(family, &OptionEditor::edited, this,
              &SettingsWindow::updateFontStyles);
    }
  }
}

void SettingsWindow::updateFontStyles() {
  const auto familyOf = [this](QLatin1StringView suffix) {
    const OptionEditor* editor = m_editors.value(fontFamilyKey + suffix);
    return editor == nullptr ? QStringList() : editor->values();
  };
  QStringList regular = familyOf({});
  if (regular.isEmpty() && !m_desktopFont.isEmpty()) {
    regular.append(m_desktopFont);
  }
  for (const QLatin1StringView suffix : fontSuffixes) {
    OptionEditor* style = m_editors.value(fontStyleKey + suffix);
    if (style == nullptr) {
      continue;
    }
    // Without an own family, a style uses the regular one.
    QStringList family = familyOf(suffix);
    if (family.isEmpty()) {
      family = regular;
    }
    style->setReference(family);
    style->setNote(family.isEmpty()
                       ? tr("Select a font family to use a style of it.")
                       : QString());
  }
}

void SettingsWindow::connectCursor() {
  OptionEditor* style = m_editors.value(cursorStyleKey);
  const OptionEditor* features = m_editors.value(shellFeaturesKey);
  if (style == nullptr || features == nullptr) {
    return;
  }
  connect(style, &OptionEditor::edited, this, [this, style] {
    if (!style->isDefault()) {
      releasePromptCursor();
    }
  });
  connect(style, &OptionEditor::noteActivated, this,
          &SettingsWindow::releasePromptCursor);
  connect(features, &OptionEditor::edited, this,
          &SettingsWindow::updateCursorNotes);
}

void SettingsWindow::updateCursorNotes() {
  const OptionEditor* features = m_editors.value(shellFeaturesKey);
  const bool promptCursor =
      features != nullptr &&
      features->values().value(0).split(u',').contains(promptCursorFeature);
  const QString newShells = tr("Shells that run now can keep their cursor.");
  if (OptionEditor* style = m_editors.value(cursorStyleKey)) {
    style->setNote(
        promptCursor
            ? tr("The shell integration shows a bar at the prompt instead. "
                 "<a href=\"use\">Use this style at the prompt too</a>")
            : newShells);
  }
  if (OptionEditor* blink = m_editors.value(cursorBlinkKey)) {
    blink->setNote(newShells);
  }
}

void SettingsWindow::releasePromptCursor() {
  const OptionEditor* features = m_editors.value(shellFeaturesKey);
  QStringList flags = features->values().value(0).split(u',');
  if (const qsizetype index = flags.indexOf(promptCursorFeature); index >= 0) {
    flags[index].prepend(QStringLiteral("no-"));
    edit(shellFeaturesKey, {flags.join(u',')});
  }
  updateCursorNotes();
}

void SettingsWindow::edit(const QString& key, const QStringList& values) {
  m_editors.value(key)->setValues(values);
  m_edited.insert(key);
  updateButtons();
}

void SettingsWindow::loadValues() {
  m_status->setText(tr("Loading the configuration…"));
  // One after the other, so that both are complete at the end.
  loadConfigValues(
      ValueSource::Defaults, this,
      [this](const std::optional<ConfigValues>& defaults) {
        loadConfigValues(
            ValueSource::Current, this,
            [this, defaults](const std::optional<ConfigValues>& current) {
              if (defaults && current) {
                showValues(*defaults, *current);
              } else {
                m_status->setText(tr("Cannot read the configuration."));
              }
            });
      });
}

void SettingsWindow::showValues(const ConfigValues& defaults,
                                const ConfigValues& current) {
  // The editors stay off, so nothing can replace a file that is not
  // readable.
  if (m_store.path().isEmpty()) {
    m_status->setText(tr("Cannot find the configuration file."));
    return;
  }
  if (!m_store.load()) {
    m_status->setText(m_store.errorString());
    return;
  }
  for (auto it = m_editors.cbegin(); it != m_editors.cend(); ++it) {
    OptionEditor* editor = it.value();
    if (editor->editsFileLines()) {
      // Ghostty adds these to the defaults, so the editor shows the user's
      // own lines: no lines is the default.
      editor->setDefaults({});
      editor->setReference(editor->option().kind == OptionKind::Keybind
                               ? defaults.value(it.key())
                               : current.value(it.key()));
      editor->setValues(m_store.file().values(it.key()));
    } else {
      editor->setDefaults(defaults.value(it.key()));
      editor->setValues(current.value(it.key(), defaults.value(it.key())));
    }
    editor->setEnabled(true);
  }
  updateFontStyles();
  updateCursorNotes();
  m_edited.clear();
  m_status->clear();
  updateButtons();
}

void SettingsWindow::filter() {
  const QString text = m_search->text().trimmed();
  const QListWidgetItem* item = m_categoryList->currentItem();
  const QString category =
      item == nullptr ? QString() : item->data(Qt::UserRole).toString();
  // A search looks in all categories.
  m_categoryList->setEnabled(text.isEmpty());
  for (auto it = m_editors.cbegin(); it != m_editors.cend(); ++it) {
    const bool visible = text.isEmpty()
                             ? m_editorCategory.value(it.key()) == category
                             : it.value()->matches(text);
    it.value()->setVisible(visible);
  }
  m_scroll->verticalScrollBar()->setValue(0);
}

void SettingsWindow::updateButtons() {
  const bool changed = !m_edited.isEmpty();
  m_buttons->button(QDialogButtonBox::Apply)->setEnabled(changed);
  setWindowModified(changed);
}

bool SettingsWindow::apply() {
  if (m_edited.isEmpty()) {
    return true;
  }
  ConfigStore::Changes changes;
  for (const QString& key : std::as_const(m_edited)) {
    const OptionEditor* editor = m_editors.value(key);
    // The default value needs no line: removing it keeps the file small
    // and lets future default changes apply.
    changes.insert(key, editor->isDefault() ? std::nullopt
                                            : std::optional(editor->values()));
  }
  const bool saved = m_store.save(changes);
  showErrors();
  if (!saved) {
    return false;
  }

  m_edited.clear();
  updateButtons();
  m_status->setText(tr("Saved to %1.").arg(m_store.path()));
  if (m_reload) {
    m_reload();
  }
  return true;
}

void SettingsWindow::showErrors() {
  for (OptionEditor* editor : std::as_const(m_editors)) {
    editor->setError(QString());
  }
  QStringList messages = {m_store.errorString()};
  for (const ConfigStore::Diagnostic& diagnostic : m_store.diagnostics()) {
    if (OptionEditor* editor = m_editors.value(diagnostic.key)) {
      editor->setError(diagnostic.message);
      editor->show();
    } else {
      messages.append(diagnostic.message);
    }
  }
  m_status->setText(messages.join(u' '));
}

void SettingsWindow::closeEvent(QCloseEvent* event) {
  if (!m_edited.isEmpty()) {
    const auto answer = QMessageBox::question(
        this, tr("Unsaved changes"),
        tr("Save the changed settings before closing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (answer == QMessageBox::Cancel ||
        (answer == QMessageBox::Save && !apply())) {
      event->ignore();
      return;
    }
  }
  event->accept();
}

}  // namespace qhostty
