#pragma once

#include "RowsDialog.h"
#include "TabColorRules.h"

namespace qhostty {

class TabColorRulesDialog final : public RowsDialog {
  Q_OBJECT

 public:
  explicit TabColorRulesDialog(const QList<TabColorRule>& rules,
                               QWidget* parent = nullptr);

  // Rules without a pattern are left out.
  [[nodiscard]] QList<TabColorRule> rules() const;

 protected:
  void fillRow(int row, const QVariant& value) override;
  [[nodiscard]] QVariant valueAt(int row) const override;
  [[nodiscard]] QVariant newValue() const override;
};

}  // namespace qhostty
