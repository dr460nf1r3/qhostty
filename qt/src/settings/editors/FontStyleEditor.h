#pragma once

#include "settings/editors/ValueEditor.h"

class QComboBox;

namespace qhostty {

// The style of a font, for example "Bold". Offers the styles of the font family
// that setReference sets, but accepts other names too.
class FontStyleEditor final : public ValueEditor {
  Q_OBJECT

 public:
  // Ghostty can turn off all styles except the regular one.
  enum class Disabling : std::uint8_t {
    Allowed,
    NotAllowed,
  };

  explicit FontStyleEditor(Disabling disabling, QWidget* parent = nullptr);

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;
  void setReference(const QStringList& families) override;

 private:
  void select(const QString& value);

  Disabling m_disabling;
  QComboBox* m_combo;
};

}  // namespace qhostty
