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

  // Whether widget is window, or a dialog of it at any level.
  [[nodiscard]] static bool owns(const QWidget* window, const QWidget* widget);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  QWidget* m_window;
};
