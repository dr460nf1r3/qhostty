#pragma once

#include <QObject>

class QDialog;
class QWidget;

// Shows the dialogs of the quick terminal above it on Wayland. A compositor
// puts normal windows below the layer of the quick terminal.
class QuickTerminalDialogs final : public QObject {
  Q_OBJECT

 public:
  // The window of the quick terminal is also the parent.
  explicit QuickTerminalDialogs(QWidget* window);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  [[nodiscard]] bool owns(const QDialog* dialog) const;

  QWidget* m_window;
};
