#include "TabColors.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QPolygonF>

#include <algorithm>
#include <array>

#if defined(QHOSTTY_HAS_KCOLORSCHEME)
#include <KColorScheme>
#endif

namespace qhostty {
namespace {

struct RoleName {
  TabColorRole role;
  const char* id;
  const char* label;
};

constexpr std::array roleNames = {
    RoleName{TabColorRole::Accent, "accent",
             QT_TRANSLATE_NOOP("TabColors", "Accent")},
    RoleName{TabColorRole::Positive, "positive",
             QT_TRANSLATE_NOOP("TabColors", "Positive")},
    RoleName{TabColorRole::Neutral, "neutral",
             QT_TRANSLATE_NOOP("TabColors", "Neutral")},
    RoleName{TabColorRole::Negative, "negative",
             QT_TRANSLATE_NOOP("TabColors", "Negative")},
    RoleName{TabColorRole::Active, "active",
             QT_TRANSLATE_NOOP("TabColors", "Active")},
    RoleName{TabColorRole::Link, "link",
             QT_TRANSLATE_NOOP("TabColors", "Link")},
    RoleName{TabColorRole::Visited, "visited",
             QT_TRANSLATE_NOOP("TabColors", "Visited")},
};

const RoleName* nameOf(TabColorRole role) {
  const auto* found =
      std::find_if(roleNames.cbegin(), roleNames.cend(),
                   [role](const RoleName& name) { return name.role == role; });
  return found == roleNames.cend() ? nullptr : found;
}

// The dot and the signs fill this square of the icon.
constexpr QRectF signSquare(2, 2, 12, 12);

QColor statusColor(CommandStatus status) {
  switch (status) {
    case CommandStatus::Failed:
      return errorColor();
    case CommandStatus::Waiting:
      return warningColor();
    case CommandStatus::Succeeded:
      if (const QColor color = tabColor(TabColorRole::Positive);
          color.isValid()) {
        return color;
      }
      break;
    case CommandStatus::Working:
    case CommandStatus::None:
      break;
  }
  return tabColor(TabColorRole::Accent);
}

void drawStatus(QPainter& painter, CommandStatus status) {
  switch (status) {
    case CommandStatus::None:
      break;
    case CommandStatus::Succeeded:
      painter.drawPolyline(QPolygonF(
          {QPointF(3.25, 8.5), QPointF(6.5, 12), QPointF(12.75, 4.5)}));
      break;
    case CommandStatus::Failed:
      painter.drawLine(QPointF(3.5, 3.5), QPointF(12.5, 12.5));
      painter.drawLine(QPointF(12.5, 3.5), QPointF(3.5, 12.5));
      break;
    case CommandStatus::Working:
      for (const qreal x : {3.25, 8.0, 12.75}) {
        painter.drawPoint(QPointF(x, 8));
      }
      break;
    case CommandStatus::Waiting: {
      // A question mark.
      constexpr QRectF bow(4.5, 3.25, 7, 5.25);
      QPainterPath path;
      path.arcMoveTo(bow, 170);
      path.arcTo(bow, 170, -260);
      path.lineTo(8, 9.25);
      painter.setBrush(Qt::NoBrush);
      painter.drawPath(path);
      painter.drawPoint(QPointF(8, 12.75));
      break;
    }
  }
}

// Calls the function with a painter for a new icon.
template <typename Draw>
QIcon drawIcon(Draw draw) {
  const qreal scale = qGuiApp->devicePixelRatio();
  QPixmap pixmap(QSize(tabIconSize, tabIconSize) * scale);
  pixmap.setDevicePixelRatio(scale);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  draw(painter);
  painter.end();
  return QIcon(pixmap);
}

}  // namespace

QList<TabColorRole> tabColorRoles() {
  QList<TabColorRole> roles;
  for (const RoleName& name : roleNames) {
    if (tabColor(name.role).isValid()) {
      roles.append(name.role);
    }
  }
  return roles;
}

QString tabColorLabel(TabColorRole role) {
  const RoleName* name = nameOf(role);
  return name == nullptr
             ? QString()
             : QCoreApplication::translate("TabColors", name->label);
}

QString tabColorId(TabColorRole role) {
  const RoleName* name = nameOf(role);
  return name == nullptr ? QString() : QString::fromLatin1(name->id);
}

TabColorRole tabColorRoleFromId(const QString& id) {
  const auto* found = std::find_if(
      roleNames.cbegin(), roleNames.cend(),
      [&id](const RoleName& name) { return id == QLatin1StringView(name.id); });
  return found == roleNames.cend() ? TabColorRole::None : found->role;
}

QColor tabColor(TabColorRole role) {
  const QPalette palette = QGuiApplication::palette();
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
  const KColorScheme scheme(QPalette::Active, KColorScheme::Window);
#endif
  switch (role) {
    case TabColorRole::None:
      return {};
    case TabColorRole::Accent:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
      return palette.color(QPalette::Accent);
#else
      return palette.color(QPalette::Highlight);
#endif
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
    case TabColorRole::Positive:
      return scheme.foreground(KColorScheme::PositiveText).color();
    case TabColorRole::Neutral:
      return scheme.foreground(KColorScheme::NeutralText).color();
    case TabColorRole::Negative:
      return scheme.foreground(KColorScheme::NegativeText).color();
    case TabColorRole::Active:
      return scheme.foreground(KColorScheme::ActiveText).color();
    case TabColorRole::Link:
      return scheme.foreground(KColorScheme::LinkText).color();
    case TabColorRole::Visited:
      return scheme.foreground(KColorScheme::VisitedText).color();
#else
    case TabColorRole::Link:
      return palette.color(QPalette::Link);
    case TabColorRole::Visited:
      return palette.color(QPalette::LinkVisited);
    // QPalette has no such colors.
    case TabColorRole::Positive:
    case TabColorRole::Neutral:
    case TabColorRole::Negative:
    case TabColorRole::Active:
      return {};
#endif
  }
  Q_UNREACHABLE_RETURN(QColor());
}

QColor errorColor() {
  const QColor color = tabColor(TabColorRole::Negative);
  return color.isValid() ? color : QColor(210, 55, 55);
}

QColor warningColor() {
  const QColor color = tabColor(TabColorRole::Neutral);
  return color.isValid() ? color : QColor(220, 145, 35);
}

QIcon tabColorIcon(TabColorRole role) {
  return tabIcon(role, CommandStatus::None, signSquare);
}

QIcon tabIcon(TabColorRole role, CommandStatus status, const QRectF& square) {
  const QColor chosen = tabColor(role);
  if (status == CommandStatus::None && !chosen.isValid()) {
    return {};
  }
  return drawIcon([&, color = chosen.isValid() ? chosen : statusColor(status)](
                      QPainter& painter) {
    painter.translate(square.topLeft());
    painter.scale(square.width() / signSquare.width(),
                  square.height() / signSquare.height());
    painter.translate(-signSquare.topLeft());
    if (status == CommandStatus::None) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(color);
      painter.drawEllipse(signSquare);
      return;
    }
    constexpr qreal width = 2.5;
    painter.setPen(
        QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    drawStatus(painter, status);
  });
}

QIcon statusIcon(CommandStatus status) {
  return tabIcon(TabColorRole::None, status, signSquare);
}

QString commandStatusLabel(CommandStatus status) {
  switch (status) {
    case CommandStatus::Succeeded:
      return QCoreApplication::translate("CommandNotification",
                                         "Command Succeeded");
    case CommandStatus::Failed:
      return QCoreApplication::translate("CommandNotification",
                                         "Command Failed");
    case CommandStatus::Working:
    case CommandStatus::Waiting:
    case CommandStatus::None:
      break;
  }
  return {};
}

QColor tabAlertColor(const QColor& text) {
  const QColor active = tabColor(TabColorRole::Active);
  const QColor mark =
      active.isValid() ? active : tabColor(TabColorRole::Accent);
  return QColor((text.red() + mark.red()) / 2,
                (text.green() + mark.green()) / 2,
                (text.blue() + mark.blue()) / 2);
}

}  // namespace qhostty
