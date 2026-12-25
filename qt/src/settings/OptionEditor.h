#pragma once

#include "settings/ConfigSchema.h"

#include <QStringList>
#include <QWidget>

class QLabel;
class QToolButton;

namespace qhostty {

class ValueEditor;

// The field of an option in the settings window: an editor that fits the kind
// of the option, a button for the documentation, and a reset button.
class OptionEditor final : public QWidget {
  Q_OBJECT

 public:
  OptionEditor(const ConfigOption& option, QWidget* parent = nullptr);

  [[nodiscard]] const ConfigOption& option() const { return m_option; }
  // The name to show, "Font size".
  [[nodiscard]] QString name() const;
  // The label for the field. nullptr if the editor shows the name.
  [[nodiscard]] QLabel* label() const { return m_label; }

  // Values in config file syntax: one entry, or one per line for
  // repeatable options. Empty means unset.
  [[nodiscard]] QStringList values() const;
  void setValues(const QStringList& values);
  void setDefaults(const QStringList& defaults);
  [[nodiscard]] bool isDefault() const;
  // Sets the default value as if the user edited it.
  void reset();
  // See ValueEditor::editsFileLines and ValueEditor::setReference.
  [[nodiscard]] bool editsFileLines() const;
  void setReference(const QStringList& values);

  // Shows an error from validation, or clears it with an empty string.
  void setError(const QString& error);
  // Shows a note about the effect of the option. A link in it emits
  // noteActivated.
  void setNote(const QString& note);
  [[nodiscard]] bool matches(const QString& text) const;

 signals:
  // The user changed or reset the value.
  void edited();
  void noteActivated();

 private:
  void updateState();

  ConfigOption m_option;
  QStringList m_defaults;
  ValueEditor* m_editor;
  QLabel* m_label = nullptr;
  QLabel* m_docs = nullptr;
  QLabel* m_error = nullptr;
  QLabel* m_note = nullptr;
  QToolButton* m_reset = nullptr;
};

}  // namespace qhostty
