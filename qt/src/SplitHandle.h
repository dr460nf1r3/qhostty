#pragma once

#include <QPoint>
#include <QWidget>

class QVariantAnimation;

// The grip at the top of a split that moves it. It shows only under the mouse.
class SplitHandle final : public QWidget {
  Q_OBJECT

 public:
  explicit SplitHandle(QWidget* parent);

  [[nodiscard]] QSize sizeHint() const override;
  [[nodiscard]] qreal opacity() const { return m_opacity; }

 signals:
  void dragStarted();

 protected:
  void enterEvent(QEnterEvent* event) override;
  void leaveEvent(QEvent* event) override;
  void hideEvent(QHideEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  void fadeTo(qreal opacity);
  void setOpacity(qreal opacity);

  QVariantAnimation* m_fade;
  qreal m_opacity = 0;
  QPoint m_dragStart;
};
