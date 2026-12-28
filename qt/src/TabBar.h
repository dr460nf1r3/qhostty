#pragma once

#include "TabColors.h"

#include <QPoint>
#include <QString>
#include <QTabBar>

#include <ghostty_ext.h>

#include <cstdint>

// The tab bar of a window: its look from the configuration, and its mouse
// actions. It does not know the terminals.
class TabBar final : public QTabBar {
  Q_OBJECT

 public:
  explicit TabBar(QWidget* parent = nullptr);

  // useTerminalColors: false if another theme has priority over
  // window-theme = ghostty.
  void applyConfig(ghostty_config_t config, bool useTerminalColors);
  [[nodiscard]] bool isAtBottom() const { return shape() == RoundedSouth; }
  struct Mark {
    qhostty::TabColorRole role = qhostty::TabColorRole::None;
    qhostty::CommandStatus status = qhostty::CommandStatus::None;
    // Explains the status.
    QString statusText = {};
    // There is new output.
    bool alert = false;
  };
  void setMark(int index, const Mark& mark);
  // The text as it is, also with "&". Use these, not setTabText and tabText.
  void setTitle(int index, const QString& title);
  [[nodiscard]] QString title(int index) const;

 signals:
  // The mouse moved a tab away from the bar.
  void tabDraggedOut(int index);
  void newTabRequested();
  // The bar shows or hides, as window-show-tab-bar tells.
  void visibilityChanged(bool visible);

 protected:
  void changeEvent(QEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void tabInserted(int index) override;
  void tabRemoved(int index) override;

 private:
  enum class Visibility : std::uint8_t {
    Always,
    Auto,
    Never,
  };

  void applyColors(ghostty_config_t config, bool useTerminalColors);
  // The part of the tab icon that is beside the capital letters of the title.
  [[nodiscard]] QRectF iconSquare(int index) const;
  void updateCloseFocus();
  void updateIcon(int index);
  void updateToolTip(int index);
  void updateVisibility();

  Visibility m_visibility = Visibility::Auto;
  bool m_closeFocusLeft = false;
  QPoint m_dragStart;
  int m_dragIndex = -1;
  int m_middleClicked = -1;
  // The button is down on the empty part of the bar.
  bool m_dragsWindow = false;
};
