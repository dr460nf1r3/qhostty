#pragma once

#include "TabColorRules.h"

#include <QDialog>

class QPushButton;
class QTableWidget;

namespace qhostty {

class TabColorRulesDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit TabColorRulesDialog(const QList<TabColorRule>& rules,
                               QWidget* parent = nullptr);

  // Rules without a pattern are left out.
  [[nodiscard]] QList<TabColorRule> rules() const;

 private:
  void insertRule(int row, const TabColorRule& rule);
  [[nodiscard]] TabColorRule ruleAt(int row) const;
  void move(int offset);
  void updateButtons();

  QTableWidget* m_table;
  QPushButton* m_remove;
  QPushButton* m_up;
  QPushButton* m_down;
};

}  // namespace qhostty
