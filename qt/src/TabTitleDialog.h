#pragma once

#include "TabTitle.h"

#include <QDialog>

class QFormLayout;
class QLineEdit;

namespace qhostty {

// Edits what the tabs show as their title.
class TabTitleDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit TabTitleDialog(const TabTitleFormat& format,
                          QWidget* parent = nullptr);

  [[nodiscard]] TabTitleFormat format() const;

 private:
  // The button in the field adds a placeholder.
  QLineEdit* addField(QFormLayout* form,
                      const QString& label,
                      const QString& text);

  QLineEdit* m_local;
  QLineEdit* m_remote;
};

}  // namespace qhostty
