#pragma once

#include "Presets.h"
#include "RowButtons.h"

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
  // The current container, also if it is not in the list.
  void fillContainers();
  // Which fields the container has.
  void updateContainerFields();

  QList<Preset> m_presets;
  QListWidget* m_list;
  QWidget* m_form;
  QLineEdit* m_name;
  QLineEdit* m_command;
  QLineEdit* m_directory;
  QPushButton* m_browse;
  QComboBox* m_container;
  QLineEdit* m_user;
  QComboBox* m_color;
  QKeySequenceEdit* m_shortcut;
  RowButtons m_rowButtons;
  ContainerList* m_containers;
};

}  // namespace qhostty
