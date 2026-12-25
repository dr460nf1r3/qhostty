#pragma once

#include "settings/ConfigSchema.h"
#include "settings/ConfigStore.h"
#include "settings/ConfigValues.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QWidget>

#include <functional>

class QDialogButtonBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QToolButton;

namespace qhostty {

class OptionEditor;

// The settings window. The options come from the generated config schema,
// the values from +show-config, and saving edits the user's config file.
class SettingsWindow final : public QWidget {
  Q_OBJECT

 public:
  // reload is called after a save, to reload the configuration. The desktop
  // font is in use if the user sets no font family, or empty.
  explicit SettingsWindow(std::function<void()> reload,
                          const QString& desktopFont = {},
                          QWidget* parent = nullptr);

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  struct Section {
    QLabel* heading = nullptr;
    // Shows or hides the options of the section. nullptr if they are always
    // visible.
    QToolButton* toggle = nullptr;
    QStringList keys;
  };

  struct Page {
    QString title;
    QList<Section> sections;
  };

  // The search field and the list of the pages.
  [[nodiscard]] QWidget* createSidebar();
  // The title, the options and the buttons.
  [[nodiscard]] QWidget* createContent();
  void buildPages();
  void addEditor(const ConfigOption& option);
  [[nodiscard]] QToolButton* createAdvancedToggle();
  // Keeps options in step that change the effect of each other.
  void connectFonts();
  void connectCursor();
  void updateFontStyles();
  void updateCursorNotes();
  // Lets cursor-style also apply at the prompt.
  void releasePromptCursor();
  // Sets a value as if the user edited it.
  void edit(const QString& key, const QStringList& values);
  void loadValues();
  void showValues(const ConfigValues& defaults, const ConfigValues& current);
  // The errors of the last save.
  void showErrors();
  // Opens the page of the option.
  void reveal(const QString& key);
  void setStatus(const QString& text);
  void filter();
  void showAdvanced(bool shown);
  // For the options of the open page.
  void restoreDefaults();
  bool apply();
  void updateButtons();
  // The open page, or nullptr during a search.
  [[nodiscard]] const Page* currentPage() const;

  std::function<void()> m_reload;
  QString m_desktopFont;
  ConfigStore m_store;
  QList<Page> m_pages;
  QHash<QString, OptionEditor*> m_editors;
  QSet<QString> m_edited;

  QLineEdit* m_search;
  QListWidget* m_pageList;
  QLabel* m_title;
  QScrollArea* m_scroll;
  QFormLayout* m_form;
  QLabel* m_status;
  QDialogButtonBox* m_buttons;
  bool m_advancedShown = false;
};

}  // namespace qhostty
