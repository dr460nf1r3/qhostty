#pragma once

#include "settings/ConfigSchema.h"
#include "settings/editors/ValueEditor.h"

#include <QList>
#include <QStringList>

#include <cstdint>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

// The editors for options with a simple value.
namespace qhostty {

class BoolEditor final : public ValueEditor {
  Q_OBJECT

 public:
  explicit BoolEditor(QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;
  bool showName(const QString& name) override;

 private:
  QCheckBox* m_box;
};

// One of the given values.
class ChoiceEditor final : public ValueEditor {
  Q_OBJECT

 public:
  enum class Unset : std::uint8_t {
    Allowed,
    NotAllowed,
  };

  ChoiceEditor(const QStringList& choices,
               Unset unset,
               QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;

 private:
  QComboBox* m_combo;
};

// Ghostty writes all flags: "name" when set, "no-name" when not.
class FlagsEditor final : public ValueEditor {
  Q_OBJECT

 public:
  explicit FlagsEditor(const QStringList& names, QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;

 private:
  QList<QCheckBox*> m_boxes;
};

class IntEditor final : public ValueEditor {
  Q_OBJECT

 public:
  IntEditor(int minimum, int maximum, QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;

 private:
  QSpinBox* m_box;
};

// A text field, with a validator or a picker for some kinds.
class TextEditor final : public ValueEditor {
  Q_OBJECT

 public:
  explicit TextEditor(OptionKind kind, QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;

 private:
  void addColorButton();
  void addPathButton();
  // A change by the user with a picker.
  void pick(const QString& text);

  QLineEdit* m_edit;
};

// One value for each line, for repeatable options.
class LinesEditor final : public ValueEditor {
  Q_OBJECT

 public:
  explicit LinesEditor(QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;
  // The effective values can contain defaults and included files.
  [[nodiscard]] bool editsFileLines() const override { return true; }

 private:
  QPlainTextEdit* m_edit;
};

}  // namespace qhostty
