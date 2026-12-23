#pragma once

#include "Presets.h"

#include <QDialog>

class QComboBox;
class QKeySequenceEdit;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace qhostty {

class PresetDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit PresetDialog(const QList<Preset>& presets,
                        QWidget* parent = nullptr);

  // Presets without a name are left out.
  [[nodiscard]] QList<Preset> presets() const;

 private:
  void add();
  void remove();
  void move(int offset);
  void showCurrent();
  void storeCurrent();
  void storeShortcut();

  QList<Preset> m_presets;
  QListWidget* m_list;
  QWidget* m_form;
  QLineEdit* m_name;
  QLineEdit* m_command;
  QLineEdit* m_directory;
  QComboBox* m_color;
  QKeySequenceEdit* m_shortcut;
  QPushButton* m_remove;
  QPushButton* m_up;
  QPushButton* m_down;
};

}  // namespace qhostty
