#pragma once

#include "settings/Shaders.h"
#include "settings/editors/ValueEditor.h"

class QComboBox;
class QLabel;
class QToolButton;
class QVBoxLayout;

namespace qhostty {

// One shader: a path, or a shader of the collection, which is downloaded.
class ShaderRow final : public QWidget {
  Q_OBJECT

 public:
  ShaderRow(const ShaderCollection& collection,
            const QString& value,
            QWidget* parent = nullptr);

  // Keeps the last path until a download has finished.
  [[nodiscard]] QString value() const { return m_value; }

 signals:
  // The user changed the value.
  void changed();
  void removeRequested();

 private:
  void choose(const Shader& shader);
  void chooseFile();
  void setPath(const QString& path);
  void setBusy(bool busy);
  void showMessage(const QString& message);

  const ShaderCollection& m_collection;
  QString m_value;
  QComboBox* m_combo;
  QToolButton* m_browse;
  QLabel* m_message;
  bool m_hadFocus = false;
};

// A list of shaders, which Ghostty runs in this order.
class ShaderEditor final : public ValueEditor {
  Q_OBJECT

 public:
  explicit ShaderEditor(
      QWidget* parent = nullptr,
      ShaderCollection collection = ShaderCollection::bundled());

  [[nodiscard]] QStringList values() const override;
  void setValues(const QStringList& values) override;
  // The effective values can contain included files.
  [[nodiscard]] bool editsFileLines() const override { return true; }

 private:
  ShaderRow* addRow(const QString& value);

  const ShaderCollection m_collection;
  // The lines up to the last empty one, which clears the shaders before it.
  QStringList m_cleared;
  QVBoxLayout* m_layout;
  QList<ShaderRow*> m_rows;
};

}  // namespace qhostty
