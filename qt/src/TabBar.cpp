#include "TabBar.h"

#include "ConfigReader.h"
#include "TextLimit.h"

#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QIcon>
#include <QMouseEvent>
#include <QPalette>
#include <QTextLayout>
#include <QVariant>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

TabBar::TabBar(QWidget* parent) : QTabBar(parent) {
  setObjectName(QStringLiteral("qhostty-tabs"));
  setDocumentMode(true);
  setMovable(true);
  setTabsClosable(true);
  setElideMode(Qt::ElideRight);
  setContextMenuPolicy(Qt::CustomContextMenu);
  setAutoFillBackground(true);
}

void TabBar::applyConfig(ghostty_config_t config, bool useTerminalColors) {
  const QByteArrayView visibility =
      qhostty::configText(config, "window-show-tab-bar");
  m_visibility = visibility == "always"  ? Visibility::Always
                 : visibility == "never" ? Visibility::Never
                                         : Visibility::Auto;
  updateVisibility();

  setExpanding(
      qhostty::configValue<bool>(config, "gtk-wide-tabs").value_or(false));
  // setExpanding moves the tabs but does not repaint them.
  update();
  setShape(qhostty::configText(config, "gtk-tabs-location") == "bottom"
               ? RoundedSouth
               : RoundedNorth);
  m_closeFocusLeft =
      qhostty::configText(config, "window-close-tab-focus") == "left";
  updateCloseFocus();

  QFont tabFont;
  const QByteArrayView family =
      qhostty::configText(config, "window-title-font-family");
  if (!family.isEmpty()) {
    tabFont.setFamily(QString::fromUtf8(family));
  }
  setFont(tabFont);
  applyColors(config, useTerminalColors);
}

void TabBar::applyColors(ghostty_config_t config, bool useTerminalColors) {
  if (!useTerminalColors ||
      qhostty::configText(config, "window-theme") != "ghostty") {
    setPalette(QPalette());
    return;
  }
  constexpr int lighter = 150;
  constexpr int darker = 150;
  constexpr int slightlyDarker = 120;
  const auto color = [config](const char* titlebar, const char* terminal) {
    return qhostty::configColor(config, titlebar)
        .value_or(qhostty::configColor(config, terminal).value_or(QColor()));
  };
  const QColor background = color("window-titlebar-background", "background");
  const QColor foreground = color("window-titlebar-foreground", "foreground");
  setPalette(QPalette(foreground, background, background.lighter(lighter),
                      background.darker(darker),
                      background.darker(slightlyDarker), foreground,
                      background));
}

void TabBar::setTitle(int index, const QString& title) {
  QString text = title;
  setTabText(index, text.replace(u'&', QStringLiteral("&&")));
  updateIcon(index);
  updateToolTip(index);
}

QString TabBar::title(int index) const {
  return tabText(index).replace(QStringLiteral("&&"), QStringLiteral("&"));
}

void TabBar::setMark(int index, const Mark& mark) {
  setTabData(index, QVariant::fromValue(mark));
  updateIcon(index);
  setTabTextColor(index, mark.alert ? qhostty::tabAlertColor(
                                          palette().color(QPalette::WindowText))
                                    : QColor());
  updateToolTip(index);
}

QRectF TabBar::iconSquare(int index) const {
  const QFontMetricsF metrics(font());
  qreal ascent = metrics.ascent();
  qreal lineHeight = metrics.height();
  // A font for a symbol in the title can move the baseline of the line.
  QTextLayout layout(title(index), font());
  layout.beginLayout();
  if (QTextLine line = layout.createLine(); line.isValid()) {
    line.setLineWidth(QWIDGETSIZE_MAX);
    ascent = line.ascent();
    lineHeight = line.height();
  }
  layout.endLayout();

  // Styles center the text on the tab, but the icon on a whole pixel above.
  const int height = tabRect(index).height();
  const qreal center = (qhostty::tabIconSize + height) / 2.0 - (height - 1) / 2;
  const qreal baseline = center + ascent - (lineHeight / 2);
  const qreal size = std::min<qreal>(metrics.capHeight(), qhostty::tabIconSize);
  const qreal scale = devicePixelRatio();
  const qreal side = std::round(size * scale) / scale;
  const qreal top = std::round((baseline - side) * scale) / scale;
  return {(qhostty::tabIconSize - side) / 2,
          std::clamp<qreal>(top, 0, qhostty::tabIconSize - side), side, side};
}

void TabBar::updateIcon(int index) {
  const auto mark = tabData(index).value<Mark>();
  const QIcon icon =
      qhostty::tabIcon(mark.role, mark.status, iconSquare(index));
  if (!icon.isNull() || !tabIcon(index).isNull()) {
    setTabIcon(index, icon);
  }
}

void TabBar::updateToolTip(int index) {
  // Screen readers read this instead of the sign.
  const QString status = tabData(index).value<Mark>().statusText;
  setTabToolTip(index, qhostty::plainToolTip(
                           status.isEmpty() ? title(index)
                                            : title(index) + u'\n' + status));
}

void TabBar::changeEvent(QEvent* event) {
  QTabBar::changeEvent(event);
  switch (event->type()) {
    case QEvent::LayoutDirectionChange:
      updateCloseFocus();
      break;
    case QEvent::FontChange:
    case QEvent::StyleChange:
      for (int index = 0; index < count(); ++index) {
        updateIcon(index);
      }
      break;
    default:
      break;
  }
}

void TabBar::mousePressEvent(QMouseEvent* event) {
  m_dragStart = event->position().toPoint();
  const int index = tabAt(m_dragStart);
  if (event->button() == Qt::MiddleButton) {
    // Since Qt 6.12, QTabBar also closes tabs on a middle click.
    m_middleClicked = index;
    return;
  }
  m_dragIndex = event->button() == Qt::LeftButton ? index : -1;
  m_dragsWindow = event->button() == Qt::LeftButton && index < 0;
  QTabBar::mousePressEvent(event);
}

void TabBar::mouseMoveEvent(QMouseEvent* event) {
  if (m_dragsWindow && event->buttons().testFlag(Qt::LeftButton)) {
    const QPoint moved = event->position().toPoint() - m_dragStart;
    if (moved.manhattanLength() >= QApplication::startDragDistance()) {
      m_dragsWindow = false;
      if (QWindow* handle = window()->windowHandle()) {
        handle->startSystemMove();
      }
    }
    return;
  }
  // Moving along the bar reorders tabs. Moving away from it starts a drag to
  // another window or to a new window.
  const int distance =
      std::abs(event->position().toPoint().y() - m_dragStart.y());
  if (m_dragIndex < 0 || !event->buttons().testFlag(Qt::LeftButton) ||
      distance <= height()) {
    QTabBar::mouseMoveEvent(event);
    return;
  }
  const int index = std::exchange(m_dragIndex, -1);
  // End the reorder drag of QTabBar first.
  QMouseEvent release(QEvent::MouseButtonRelease, event->position(),
                      event->globalPosition(), Qt::LeftButton, Qt::NoButton,
                      event->modifiers());
  QTabBar::mouseReleaseEvent(&release);
  // The drag can delete this bar.
  emit tabDraggedOut(index);
}

void TabBar::mouseReleaseEvent(QMouseEvent* event) {
  m_dragIndex = -1;
  m_dragsWindow = false;
  if (event->button() == Qt::MiddleButton) {
    const int index = std::exchange(m_middleClicked, -1);
    if (index >= 0 && index == tabAt(event->position().toPoint())) {
      emit tabCloseRequested(index);
    }
    return;
  }
  QTabBar::mouseReleaseEvent(event);
}

void TabBar::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton &&
      tabAt(event->position().toPoint()) < 0) {
    emit newTabRequested();
    return;
  }
  QTabBar::mouseDoubleClickEvent(event);
}

void TabBar::tabInserted(int index) {
  QTabBar::tabInserted(index);
  updateVisibility();
}

void TabBar::tabRemoved(int index) {
  QTabBar::tabRemoved(index);
  updateVisibility();
}

void TabBar::updateCloseFocus() {
  // QTabBar counts left and right by index. In a right-to-left layout the
  // bar is mirrored, so swap them to follow the bar as shown.
  const bool left = m_closeFocusLeft != (layoutDirection() == Qt::RightToLeft);
  setSelectionBehaviorOnRemove(left ? SelectLeftTab : SelectRightTab);
}

void TabBar::updateVisibility() {
  const bool visible = m_visibility == Visibility::Always ||
                       (m_visibility == Visibility::Auto && count() > 1);
  setVisible(visible);
  emit visibilityChanged(visible);
}
