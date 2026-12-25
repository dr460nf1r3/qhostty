#pragma once

#include <QStringList>
#include <QWidget>

namespace qhostty {

struct ConfigOption;

// The editor for the value of an option.
class ValueEditor : public QWidget {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(ValueEditor)

 public:
  explicit ValueEditor(QWidget* parent = nullptr) : QWidget(parent) {}
  ~ValueEditor() override = default;

  // Values in config file syntax: one entry, or one per line for repeatable
  // options. Empty means unset.
  [[nodiscard]] virtual QStringList values() const = 0;
  // Does not emit changed.
  virtual void setValues(const QStringList& values) = 0;
  // Values to show next to the edited ones: the defaults for keybinds,
  // the current colors for the palette, the font family for a font style.
  virtual void setReference(const QStringList&) {}
  // True if the editor edits only the lines of the user's config file, not
  // the effective values. Ghostty adds these to the defaults.
  [[nodiscard]] virtual bool editsFileLines() const { return false; }

  // Shows the name of the option in the editor, as a check box does. False if
  // the editor needs a label.
  virtual bool showName(const QString&) { return false; }

 signals:
  // The user changed the value.
  void changed();
};

// Returns the editor that fits the kind of the option.
[[nodiscard]] ValueEditor* createValueEditor(const ConfigOption& option,
                                             QWidget* parent);

}  // namespace qhostty
