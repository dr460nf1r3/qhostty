#include "TabColors.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>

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
  const QColor color = tabColor(role);
  if (!color.isValid()) {
    return {};
  }
  constexpr int size = 16;
  constexpr int margin = 2;
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(color);
  painter.drawEllipse(pixmap.rect().adjusted(margin, margin, -margin, -margin));
  return QIcon(pixmap);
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
