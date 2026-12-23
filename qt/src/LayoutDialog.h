#pragma once

#include <QDialog>
#include <QStringList>

class QCheckBox;
class QLineEdit;

namespace qhostty {

// Asks for the name of a layout, and if its commands start again.
class LayoutDialog final : public QDialog {
  Q_OBJECT

 public:
  LayoutDialog(const QStringList& commands,
               const QStringList& existingNames,
               QWidget* parent = nullptr);

  [[nodiscard]] QString name() const;
  [[nodiscard]] bool includesCommands() const;

 private:
  QLineEdit* m_name;
  QCheckBox* m_commands;
};

}  // namespace qhostty
