#include "settings/SettingsWindow.h"

#include "settings/ConfigSchema.h"
#include "settings/OptionEditor.h"
#include "settings/SettingsHints.h"
#include "settings/SettingsPages.h"

#include <QCloseEvent>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace qhostty {
namespace {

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
constexpr QWidget* noLabel = nullptr;
constexpr int pageIconSize = 22;
constexpr int pageRowHeight = 36;
// Long lines are hard to read in a wide window.
constexpr int maximumFormWidth = 860;
constexpr qreal titleScale = 1.5;
constexpr qreal headingScale = 1.2;

void scaleFont(QWidget* widget, qreal scale) {
  QFont font = widget->font();
  font.setPointSizeF(font.pointSizeF() * scale);
  widget->setFont(font);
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

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(createSidebar());
  auto* line = new QFrame(this);
  line->setFrameShape(QFrame::VLine);
  line->setFrameShadow(QFrame::Sunken);
  layout->addWidget(line);
  layout->addWidget(createContent(), 1);

  auto* closeShortcut = new QShortcut(QKeySequence::Cancel, this);
  connect(closeShortcut, &QShortcut::activated, this, &QWidget::close);

  buildPages();
  connectFonts();
  connectCursor();
  connect(m_search, &QLineEdit::textChanged, this, &SettingsWindow::filter);
  connect(m_pageList, &QListWidget::currentRowChanged, this,
          &SettingsWindow::filter);
  m_pageList->setCurrentRow(0);
  loadValues();
}

QWidget* SettingsWindow::createSidebar() {
  auto* sidebar = new QWidget(this);
  sidebar->setBackgroundRole(QPalette::Base);
  sidebar->setAutoFillBackground(true);
  auto* layout = new QVBoxLayout(sidebar);
  m_search = new QLineEdit(sidebar);
  m_search->setPlaceholderText(tr("Search settings"));
  m_search->setClearButtonEnabled(true);
  layout->addWidget(m_search);
  m_pageList = new QListWidget(sidebar);
  m_pageList->setFrameShape(QFrame::NoFrame);
  m_pageList->setIconSize({pageIconSize, pageIconSize});
  m_pageList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  // The open page stays clear while an option has the focus.
  QPalette palette = m_pageList->palette();
  for (const auto role : {QPalette::Highlight, QPalette::HighlightedText}) {
    palette.setColor(QPalette::Inactive, role,
                     palette.color(QPalette::Active, role));
  }
  m_pageList->setPalette(palette);
  layout->addWidget(m_pageList, 1);
  return sidebar;
}

QWidget* SettingsWindow::createContent() {
  auto* content = new QWidget(this);
  auto* layout = new QVBoxLayout(content);
  m_title = new QLabel(content);
  scaleFont(m_title, titleScale);
  layout->addWidget(m_title);

  m_scroll = new QScrollArea(content);
  m_scroll->setWidgetResizable(true);
  m_scroll->setFrameShape(QFrame::NoFrame);
  auto* page = new QWidget(m_scroll);
  auto* form = new QWidget(page);
  form->setMaximumWidth(maximumFormWidth);
  // The desktop style decides how the labels align.
  m_form = new QFormLayout(form);
  m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  m_form->setContentsMargins(0, 0, 0, 0);
  auto* center = new QHBoxLayout(page);
  center->addStretch(1);
  center->addWidget(form, maximumFormWidth);
  center->addStretch(1);
  m_scroll->setWidget(page);
  layout->addWidget(m_scroll, 1);

  m_status = new QLabel(content);
  m_status->setWordWrap(true);
  m_status->hide();
  layout->addWidget(m_status);

  m_buttons = new QDialogButtonBox(
      QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Ok |
          QDialogButtonBox::Apply | QDialogButtonBox::Cancel,
      content);
  layout->addWidget(m_buttons);
  QPushButton* defaults = m_buttons->button(QDialogButtonBox::RestoreDefaults);
  defaults->setToolTip(tr("Use the default values for all options here"));
  connect(defaults, &QPushButton::clicked, this,
          &SettingsWindow::restoreDefaults);
  connect(m_buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked,
          this, &SettingsWindow::apply);
  connect(m_buttons, &QDialogButtonBox::accepted, this, [this] {
    if (apply()) {
      close();
    }
  });
  connect(m_buttons, &QDialogButtonBox::rejected, this, &QWidget::close);
  return content;
}

void SettingsWindow::buildPages() {
  const QJsonObject hints = loadSettingsHints();
  const QList<ConfigOption> options = visibleOptions(loadConfigSchema(), hints);
  QHash<QString, ConfigOption> optionOf;
  for (const ConfigOption& option : options) {
    optionOf.insert(option.key, option);
  }

  const QList<SettingsPage> pages = settingsPages(options, hints);
  m_pages.reserve(pages.size());
  // Rows with and without an icon do not align.
  const bool icons = std::all_of(
      pages.cbegin(), pages.cend(),
      [](const SettingsPage& page) { return QIcon::hasThemeIcon(page.icon); });
  for (const SettingsPage& page : pages) {
    auto* item = new QListWidgetItem(page.title, m_pageList);
    if (icons) {
      item->setIcon(QIcon::fromTheme(page.icon));
    }
    item->setSizeHint({m_pageList->sizeHintForColumn(0), pageRowHeight});

    Page added = {page.title, {}};
    for (const SettingsSection& section : page.sections) {
      Section row = {nullptr, nullptr, section.keys};
      if (section.advanced) {
        row.toggle = createAdvancedToggle();
        m_form->addRow(noLabel, row.toggle);
      } else if (!section.title.isEmpty()) {
        row.heading = new QLabel(section.title, m_form->parentWidget());
        scaleFont(row.heading, headingScale);
        row.heading->setContentsMargins(
            0, row.heading->fontMetrics().height() / 2, 0, 0);
        m_form->addRow(noLabel, row.heading);
      }
      for (const QString& key : section.keys) {
        addEditor(optionOf.value(key));
      }
      added.sections.append(row);
    }
    m_pages.append(added);
  }
  const int margin = m_pageList->style()->pixelMetric(
      QStyle::PM_ScrollBarExtent, nullptr, m_pageList);
  m_pageList->setFixedWidth(m_pageList->sizeHintForColumn(0) + margin);
}

void SettingsWindow::addEditor(const ConfigOption& option) {
  auto* editor = new OptionEditor(option, m_form->parentWidget());
  editor->setEnabled(false);
  m_form->addRow(editor->label(), editor);
  m_editors.insert(option.key, editor);
  connect(editor, &OptionEditor::edited, this, [this, key = option.key] {
    m_edited.insert(key);
    updateButtons();
  });
}

QToolButton* SettingsWindow::createAdvancedToggle() {
  auto* toggle = new QToolButton(m_form->parentWidget());
  toggle->setText(tr("Advanced"));
  toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  toggle->setArrowType(Qt::RightArrow);
  toggle->setAutoRaise(true);
  connect(toggle, &QToolButton::clicked, this,
          [this] { showAdvanced(!m_advancedShown); });
  return toggle;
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
    // One note is enough.
    style->setNote(family.isEmpty() && suffix.isEmpty()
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
  setStatus(tr("Loading the configuration…"));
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
                setStatus(tr("Cannot read the configuration."));
              }
            });
      });
}

void SettingsWindow::showValues(const ConfigValues& defaults,
                                const ConfigValues& current) {
  // The editors stay off, so nothing can replace a file that is not
  // readable.
  if (m_store.path().isEmpty()) {
    setStatus(tr("Cannot find the configuration file."));
    return;
  }
  if (!m_store.load()) {
    setStatus(m_store.errorString());
    return;
  }
  for (auto it = m_editors.cbegin(); it != m_editors.cend(); ++it) {
    OptionEditor* editor = it.value();
    const QStringList initial = defaults.value(it.key());
    const QStringList value = current.value(it.key(), initial);
    const QStringList lines = m_store.file().values(it.key());
    if (editor->editsFileLines()) {
      // Ghostty adds these to the defaults, so the editor shows the user's
      // own lines: no lines is the default.
      editor->setDefaults({});
      editor->setReference(
          editor->option().kind == OptionKind::Keybind ? initial : value);
      editor->setValues(lines);
    } else {
      // Without a line of the user, the value comes from a theme, from an
      // included file or from the desktop. There is nothing to reset then.
      editor->setDefaults(lines.isEmpty() ? value : initial);
      editor->setValues(value);
    }
    editor->setEnabled(true);
  }
  updateFontStyles();
  updateCursorNotes();
  m_edited.clear();
  setStatus({});
  updateButtons();
}

const SettingsWindow::Page* SettingsWindow::currentPage() const {
  const int row = m_pageList->currentRow();
  return row < 0 || !m_search->text().trimmed().isEmpty() ? nullptr
                                                          : &m_pages.at(row);
}

void SettingsWindow::filter() {
  // A search looks in all pages.
  const QString text = m_search->text().trimmed();
  const Page* current = currentPage();
  m_pageList->setEnabled(text.isEmpty());
  m_title->setText(current == nullptr ? tr("Search Results") : current->title);
  for (const Page& page : std::as_const(m_pages)) {
    const bool open = &page == current;
    for (const Section& section : page.sections) {
      if (section.heading != nullptr) {
        m_form->setRowVisible(section.heading, open);
      }
      if (section.toggle != nullptr) {
        m_form->setRowVisible(section.toggle, open);
        section.toggle->setArrowType(m_advancedShown ? Qt::DownArrow
                                                     : Qt::RightArrow);
      }
      const bool shown = open && (section.toggle == nullptr || m_advancedShown);
      for (const QString& key : section.keys) {
        OptionEditor* editor = m_editors.value(key);
        m_form->setRowVisible(editor,
                              text.isEmpty() ? shown : editor->matches(text));
      }
    }
  }
  m_scroll->verticalScrollBar()->setValue(0);
  updateButtons();
}

void SettingsWindow::showAdvanced(bool shown) {
  m_advancedShown = shown;
  const int position = m_scroll->verticalScrollBar()->value();
  filter();
  m_scroll->verticalScrollBar()->setValue(position);
}

void SettingsWindow::reveal(const QString& key) {
  for (qsizetype index = 0; index < m_pages.size(); ++index) {
    for (const Section& section : m_pages.at(index).sections) {
      if (section.keys.contains(key)) {
        m_advancedShown = m_advancedShown || section.toggle != nullptr;
        m_search->clear();
        m_pageList->setCurrentRow(static_cast<int>(index));
        filter();
        // The new rows have no place before this.
        m_form->activate();
        m_scroll->ensureWidgetVisible(m_editors.value(key));
        return;
      }
    }
  }
}

void SettingsWindow::restoreDefaults() {
  const Page* page = currentPage();
  if (page == nullptr) {
    return;
  }
  for (const Section& section : page->sections) {
    for (const QString& key : section.keys) {
      m_editors.value(key)->reset();
    }
  }
}

void SettingsWindow::setStatus(const QString& text) {
  m_status->setText(text);
  m_status->setVisible(!text.isEmpty());
}

void SettingsWindow::updateButtons() {
  const bool changed = !m_edited.isEmpty();
  m_buttons->button(QDialogButtonBox::Apply)->setEnabled(changed);
  setWindowModified(changed);

  const auto hasOwnValue = [this](const Section& section) {
    return std::any_of(section.keys.cbegin(), section.keys.cend(),
                       [this](const QString& key) {
                         const OptionEditor* editor = m_editors.value(key);
                         return editor->isEnabled() && !editor->isDefault();
                       });
  };
  const Page* page = currentPage();
  m_buttons->button(QDialogButtonBox::RestoreDefaults)
      ->setEnabled(page != nullptr &&
                   std::any_of(page->sections.cbegin(), page->sections.cend(),
                               hasOwnValue));
  if (page != nullptr) {
    for (const Section& section : page->sections) {
      if (section.toggle != nullptr) {
        // As the name of a changed option.
        QFont font = section.toggle->font();
        font.setBold(hasOwnValue(section));
        section.toggle->setFont(font);
      }
    }
  }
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
  setStatus(tr("Saved to %1.").arg(m_store.path()));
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
  QString first;
  for (const ConfigStore::Diagnostic& diagnostic : m_store.diagnostics()) {
    if (OptionEditor* editor = m_editors.value(diagnostic.key)) {
      editor->setError(diagnostic.message);
      first = first.isEmpty() ? diagnostic.key : first;
    } else {
      messages.append(diagnostic.message);
    }
  }
  setStatus(messages.join(u' ').trimmed());
  if (!first.isEmpty()) {
    reveal(first);
  }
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
