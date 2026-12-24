#pragma once

#include "settings/ConfigStore.h"
#include "settings/ConfigValues.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QWidget>

#include <functional>

class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QVBoxLayout;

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
  struct Category {
    QString id;
    QString title;
    QString icon;
    QStringList prefixes;
  };

  void buildCategories();
  void buildEditors();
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
  void filter();
  bool apply();
  void updateButtons();
  [[nodiscard]] QString categoryOf(const QString& key) const;

  std::function<void()> m_reload;
  QString m_desktopFont;
  ConfigStore m_store;
  QList<Category> m_categories;
  QStringList m_hidden;
  QHash<QString, OptionEditor*> m_editors;
  QHash<QString, QString> m_editorCategory;
  QSet<QString> m_edited;

  QLineEdit* m_search;
  QListWidget* m_categoryList;
  QScrollArea* m_scroll;
  QVBoxLayout* m_rows;
  QLabel* m_status;
  QDialogButtonBox* m_buttons;
};

}  // namespace qhostty
