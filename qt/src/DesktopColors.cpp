#include "DesktopColors.h"

#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

#include <algorithm>
#include <array>

#if defined(QHOSTTY_HAS_KCOLORSCHEME)
#include <kcolorscheme_version.h>
#include <KColorScheme>
#include <KColorSchemeManager>
#include <QModelIndex>
#endif

namespace qhostty {
namespace {

// Whether KColorSchemeManager sets the colors. The style hints do not know
// its scheme.
bool managerActive = false;

QColor accentColor(const QPalette& palette) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  return palette.color(QPalette::Active, QPalette::Accent);
#else
  return palette.color(QPalette::Active, QPalette::Highlight);
#endif
}

void addColor(QByteArray& config, const QByteArray& option,
              const QColor& color) {
  config += option + " = " + color.name(QColor::HexRgb).toLatin1() + '\n';
}

#if defined(QHOSTTY_HAS_KCOLORSCHEME)
QColor mix(const QColor& from, const QColor& to, float amount) {
  const auto channel = [amount](float a, float b) {
    return std::clamp(a + (b - a) * amount, 0.0F, 1.0F);
  };
  return QColor::fromRgbF(channel(from.redF(), to.redF()),
                          channel(from.greenF(), to.greenF()),
                          channel(from.blueF(), to.blueF()));
}

// Red, green, yellow, blue, magenta and cyan from the roles of the scheme.
void addAnsiColors(QByteArray& config, const QColor& background,
                   const QColor& text) {
  constexpr float brightAmount = 0.25F;
  const KColorScheme scheme(QPalette::Active, KColorScheme::View);
  const auto role = [&scheme](KColorScheme::ForegroundRole id) {
    return scheme.foreground(id).color();
  };
  const QColor green = role(KColorScheme::PositiveText);
  const QColor blue = role(KColorScheme::LinkText);
  const bool dark = background.lightnessF() < text.lightnessF();
  const QColor& black = dark ? background : text;
  const QColor& white = dark ? text : background;
  const std::array<QColor, 8> colors = {
      mix(black, white, 0.15F),
      role(KColorScheme::NegativeText),
      green,
      role(KColorScheme::NeutralText),
      blue,
      role(KColorScheme::VisitedText),
      mix(blue, green, 0.5F),
      mix(white, black, 0.15F),
  };
  for (size_t index = 0; index < colors.size(); ++index) {
    const QByteArray number = QByteArray::number(int(index));
    const QByteArray brightNumber =
        QByteArray::number(int(index + colors.size()));
    addColor(config, "palette = " + number, colors[index]);
    addColor(config, "palette = " + brightNumber,
             index == 0 ? mix(black, white, 0.45F)
                        : mix(colors[index], text, brightAmount));
  }
}
#endif

}  // namespace

QByteArray desktopColorConfig() {
  const QPalette palette = QGuiApplication::palette();
  const QColor background = palette.color(QPalette::Active, QPalette::Base);
  const QColor text = palette.color(QPalette::Active, QPalette::Text);
  // An empty value removes the theme of the user.
  QByteArray config = "theme =\n";
  addColor(config, "background", background);
  addColor(config, "foreground", text);
  addColor(config, "selection-background",
           palette.color(QPalette::Active, QPalette::Highlight));
  addColor(config, "selection-foreground",
           palette.color(QPalette::Active, QPalette::HighlightedText));
  addColor(config, "cursor-color", accentColor(palette));
  addColor(config, "cursor-text", background);
#if defined(QHOSTTY_HAS_KCOLORSCHEME)
  addAnsiColors(config, background, text);
#endif
  return config;
}

bool setApplicationColorScheme([[maybe_unused]] Qt::ColorScheme scheme) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  QGuiApplication::styleHints()->setColorScheme(scheme);
#endif
#if defined(QHOSTTY_HAS_KCOLORSCHEME) && \
    KCOLORSCHEME_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  // Plasma can ignore the request of Qt. Do not start the manager without
  // need, because it takes over the palette.
  const bool desktop = scheme == Qt::ColorScheme::Unknown;
  if (desktop ? !managerActive : applicationColorScheme() == scheme) {
    return false;
  }
  auto* manager = KColorSchemeManager::instance();
  manager->setAutosaveChanges(false);
  manager->activateScheme(manager->indexForSchemeId(
      desktop                           ? QString()
      : scheme == Qt::ColorScheme::Dark ? QStringLiteral("BreezeDark")
                                        : QStringLiteral("BreezeLight")));
  managerActive = !desktop;
  return true;
#else
  return false;
#endif
}

Qt::ColorScheme applicationColorScheme() {
  const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
  if (!managerActive && scheme != Qt::ColorScheme::Unknown) {
    return scheme;
  }
  const QPalette palette = QGuiApplication::palette();
  return palette.color(QPalette::Window).lightness() <
                 palette.color(QPalette::WindowText).lightness()
             ? Qt::ColorScheme::Dark
             : Qt::ColorScheme::Light;
}

}  // namespace qhostty
