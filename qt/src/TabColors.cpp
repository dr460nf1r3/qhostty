#include "TabColors.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>

#if defined(QHOSTTY_HAS_KCOLORSCHEME)
#include <KColorScheme>
#endif

namespace qhostty {
namespace {

QString label(const char* text) {
  return QCoreApplication::translate("TabColors", text);
}

}  // namespace

QList<TabColorRole> tabColorRoles() {
  QList<TabColorRole> roles{
      {QStringLiteral("accent"), label(QT_TRANSLATE_NOOP("TabColors", "Accent"))},
  };
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
  roles += {
      {QStringLiteral("positive"),
       label(QT_TRANSLATE_NOOP("TabColors", "Positive"))},
      {QStringLiteral("neutral"),
       label(QT_TRANSLATE_NOOP("TabColors", "Neutral"))},
      {QStringLiteral("negative"),
       label(QT_TRANSLATE_NOOP("TabColors", "Negative"))},
      {QStringLiteral("active"),
       label(QT_TRANSLATE_NOOP("TabColors", "Active"))},
  };
#endif
  roles += {
      {QStringLiteral("link"), label(QT_TRANSLATE_NOOP("TabColors", "Link"))},
      {QStringLiteral("visited"),
       label(QT_TRANSLATE_NOOP("TabColors", "Visited"))},
  };
  return roles;
}

QColor tabColor(const QString& id) {
  const QPalette palette = QGuiApplication::palette();
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
  const KColorScheme scheme(QPalette::Active, KColorScheme::Window);
  if (id == QStringLiteral("positive")) {
    return scheme.foreground(KColorScheme::PositiveText).color();
  }
  if (id == QStringLiteral("neutral")) {
    return scheme.foreground(KColorScheme::NeutralText).color();
  }
  if (id == QStringLiteral("negative")) {
    return scheme.foreground(KColorScheme::NegativeText).color();
  }
  if (id == QStringLiteral("active")) {
    return scheme.foreground(KColorScheme::ActiveText).color();
  }
  if (id == QStringLiteral("link")) {
    return scheme.foreground(KColorScheme::LinkText).color();
  }
  if (id == QStringLiteral("visited")) {
    return scheme.foreground(KColorScheme::VisitedText).color();
  }
#endif
  if (id == QStringLiteral("accent")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    return palette.color(QPalette::Accent);
#else
    return palette.color(QPalette::Highlight);
#endif
  }
  if (id == QStringLiteral("link")) {
    return palette.color(QPalette::Link);
  }
  if (id == QStringLiteral("visited")) {
    return palette.color(QPalette::LinkVisited);
  }
  return {};
}

QColor tabAlertColor() {
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
  return tabColor(QStringLiteral("active"));
#else
  return tabColor(QStringLiteral("accent"));
#endif
}

}  // namespace qhostty
