#pragma once

#include "RowsDialog.h"
#include "TextPatterns.h"

namespace qhostty {

class TextPatternsDialog final : public RowsDialog {
  Q_OBJECT

 public:
  explicit TextPatternsDialog(const QList<TextPattern>& patterns,
                              QWidget* parent = nullptr);

  // Rows without a pattern are left out.
  [[nodiscard]] QList<TextPattern> patterns() const;

 protected:
  void fillRow(int row, const QVariant& value) override;
  [[nodiscard]] QVariant valueAt(int row) const override;
  [[nodiscard]] QVariant newValue() const override;

 private:
  void validate();
};

}  // namespace qhostty
