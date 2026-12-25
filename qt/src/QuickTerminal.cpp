#include "QuickTerminal.h"

#include "ConfigReader.h"
#include "MainWindow.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QCursor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

#ifdef QHOSTTY_HAS_LAYER_SHELL
#include <LayerShellQt/window.h>
#endif
#ifdef QHOSTTY_HAS_KWINDOWSYSTEM
#include <KWindowEffects>
#include <KX11Extras>
#include <NETWM>
#endif

#include <algorithm>
#include <chrono>

namespace {
using namespace std::chrono_literals;
using qhostty::configText;
using qhostty::configValue;

// The sizes of Ghostty for a terminal without quick-terminal-size.
constexpr int defaultLongSide = 800;
constexpr int defaultShortSide = 400;
#ifdef QHOSTTY_HAS_LAYER_SHELL
constexpr int screenMargin = 20;
#endif

int configSize(const ghostty_quick_terminal_size_s& value,
               int parent,
               int fallback) {
  switch (value.tag) {
    case GHOSTTY_QUICK_TERMINAL_SIZE_PERCENTAGE:
      return qRound(value.value.percentage / 100.0 * parent);
    case GHOSTTY_QUICK_TERMINAL_SIZE_PIXELS:
      return static_cast<int>(value.value.pixels);
    case GHOSTTY_QUICK_TERMINAL_SIZE_NONE:
      break;
  }
  return fallback;
}

QuickTerminalSettings::Position positionFrom(QByteArrayView name) {
  using Position = QuickTerminalSettings::Position;
  if (name == "bottom") {
    return Position::Bottom;
  }
  if (name == "left") {
    return Position::Left;
  }
  if (name == "right") {
    return Position::Right;
  }
  return name == "center" ? Position::Center : Position::Top;
}

QuickTerminalSettings::Layer layerFrom(QByteArrayView name) {
  using Layer = QuickTerminalSettings::Layer;
  if (name == "background") {
    return Layer::Background;
  }
  if (name == "bottom") {
    return Layer::Bottom;
  }
  return name == "overlay" ? Layer::Overlay : Layer::Top;
}

QuickTerminalSettings::KeyboardInteractivity interactivityFrom(
    QByteArrayView name) {
  using Interactivity = QuickTerminalSettings::KeyboardInteractivity;
  if (name == "none") {
    return Interactivity::None;
  }
  return name == "exclusive" ? Interactivity::Exclusive
                             : Interactivity::OnDemand;
}

// Wayland: the compositor places the window at the edge of the screen.
void applyLayerShell([[maybe_unused]] QWindow* window,
                     [[maybe_unused]] QScreen* screen,
                     [[maybe_unused]] QSize size,
                     [[maybe_unused]] const QuickTerminalSettings& settings) {
#ifdef QHOSTTY_HAS_LAYER_SHELL
  auto* layer = LayerShellQt::Window::get(window);
  LayerShellQt::Window::Anchors anchors = {};
  QMargins margins(screenMargin, screenMargin, screenMargin, screenMargin);
  switch (settings.position) {
    case QuickTerminalSettings::Position::Top:
      anchors = LayerShellQt::Window::AnchorTop;
      margins.setTop(0);
      break;
    case QuickTerminalSettings::Position::Bottom:
      anchors = LayerShellQt::Window::AnchorBottom;
      margins.setBottom(0);
      break;
    case QuickTerminalSettings::Position::Left:
      anchors = LayerShellQt::Window::AnchorLeft;
      margins.setLeft(0);
      break;
    case QuickTerminalSettings::Position::Right:
      anchors = LayerShellQt::Window::AnchorRight;
      margins.setRight(0);
      break;
    case QuickTerminalSettings::Position::Center:
      break;
  }
  layer->setAnchors(anchors);
  layer->setMargins(margins);
  layer->setDesiredSize(size);
  layer->setExclusiveZone(0);
  layer->setScope(settings.scope);
  layer->setScreen(screen);
  switch (settings.layer) {
    case QuickTerminalSettings::Layer::Background:
      layer->setLayer(LayerShellQt::Window::LayerBackground);
      break;
    case QuickTerminalSettings::Layer::Bottom:
      layer->setLayer(LayerShellQt::Window::LayerBottom);
      break;
    case QuickTerminalSettings::Layer::Top:
      layer->setLayer(LayerShellQt::Window::LayerTop);
      break;
    case QuickTerminalSettings::Layer::Overlay:
      layer->setLayer(LayerShellQt::Window::LayerOverlay);
      break;
  }
  switch (settings.keyboardInteractivity) {
    case QuickTerminalSettings::KeyboardInteractivity::None:
      layer->setKeyboardInteractivity(
          LayerShellQt::Window::KeyboardInteractivityNone);
      break;
    case QuickTerminalSettings::KeyboardInteractivity::OnDemand:
      layer->setKeyboardInteractivity(
          LayerShellQt::Window::KeyboardInteractivityOnDemand);
      break;
    case QuickTerminalSettings::KeyboardInteractivity::Exclusive:
      layer->setKeyboardInteractivity(
          LayerShellQt::Window::KeyboardInteractivityExclusive);
      break;
  }
  layer->setActivateOnShow(settings.keyboardInteractivity !=
                           QuickTerminalSettings::KeyboardInteractivity::None);
#endif
}

void applyWindowEffects(
    [[maybe_unused]] QWindow* window,
    [[maybe_unused]] const QuickTerminalSettings& settings) {
#ifdef QHOSTTY_HAS_KWINDOWSYSTEM
  if (QGuiApplication::platformName() == QStringLiteral("xcb")) {
    KX11Extras::setOnAllDesktops(window->winId(), true);
    NET::States states = NET::SkipTaskbar | NET::SkipPager | NET::SkipSwitcher;
    if (settings.layer == QuickTerminalSettings::Layer::Background ||
        settings.layer == QuickTerminalSettings::Layer::Bottom) {
      states |= NET::KeepBelow;
    } else {
      states |= NET::KeepAbove;
    }
    KX11Extras::setState(window->winId(), states);
    KX11Extras::setType(window->winId(), NET::Utility);
  }
  if (!KWindowEffects::isEffectAvailable(KWindowEffects::Slide)) {
    return;
  }
  KWindowEffects::SlideFromLocation edge = KWindowEffects::NoEdge;
  switch (settings.position) {
    case QuickTerminalSettings::Position::Top:
      edge = KWindowEffects::TopEdge;
      break;
    case QuickTerminalSettings::Position::Bottom:
      edge = KWindowEffects::BottomEdge;
      break;
    case QuickTerminalSettings::Position::Left:
      edge = KWindowEffects::LeftEdge;
      break;
    case QuickTerminalSettings::Position::Right:
      edge = KWindowEffects::RightEdge;
      break;
    case QuickTerminalSettings::Position::Center:
      break;
  }
  KWindowEffects::slideWindow(window, edge);
#endif
}

// On Wayland, Qt knows the position of the mouse only above its own windows.
QScreen* activeKWinScreen() {
  const QList<QScreen*> screens = QGuiApplication::screens();
  if (screens.size() < 2 ||
      !QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
    return nullptr;
  }
  constexpr std::chrono::milliseconds timeout = 100ms;
  QDBusMessage request = QDBusMessage::createMethodCall(
      QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
      QStringLiteral("org.kde.KWin"), QStringLiteral("activeOutputName"));
  request.setAutoStartService(false);
  const QDBusReply<QString> name = QDBusConnection::sessionBus().call(
      request, QDBus::Block, static_cast<int>(timeout.count()));
  const auto found = std::find_if(
      screens.cbegin(), screens.cend(), [&name](const QScreen* screen) {
        return name.isValid() && screen->name() == name.value();
      });
  return found == screens.cend() ? nullptr : *found;
}

}  // namespace

QuickTerminalSettings QuickTerminalSettings::fromConfig(
    ghostty_config_t config) {
  QuickTerminalSettings result;
  result.position = positionFrom(configText(config, "quick-terminal-position"));
  result.screen = configText(config, "quick-terminal-screen") == "mouse"
                      ? Screen::Mouse
                      : Screen::Main;
  result.layer = layerFrom(configText(config, "gtk-quick-terminal-layer"));
  result.keyboardInteractivity = interactivityFrom(
      configText(config, "quick-terminal-keyboard-interactivity"));
  result.size = configValue<ghostty_config_quick_terminal_size_s>(
                    config, "quick-terminal-size")
                    .value_or(result.size);
  result.autohide = configValue<bool>(config, "quick-terminal-autohide")
                        .value_or(result.autohide);
  if (const QByteArrayView scope =
          configText(config, "gtk-quick-terminal-namespace");
      !scope.isEmpty()) {
    result.scope = QString::fromUtf8(scope);
  }
  return result;
}

QScreen* QuickTerminalSettings::targetScreen() const {
  if (screen == Screen::Mouse) {
    if (QScreen* active = activeKWinScreen()) {
      return active;
    }
    if (QScreen* hovered = QGuiApplication::screenAt(QCursor::pos())) {
      return hovered;
    }
  }
  if (QScreen* primary = QGuiApplication::primaryScreen()) {
    return primary;
  }
  return QGuiApplication::screens().value(0, nullptr);
}

QRect QuickTerminalSettings::geometry(const QRect& screenGeometry) const {
  const int screenWidth = screenGeometry.width();
  const int screenHeight = screenGeometry.height();
  int width = 0;
  int height = 0;

  switch (position) {
    case Position::Left:
    case Position::Right:
      width = configSize(size.primary, screenWidth, defaultShortSide);
      height = configSize(size.secondary, screenHeight, screenHeight);
      break;
    case Position::Top:
    case Position::Bottom:
      width = configSize(size.secondary, screenWidth, screenWidth);
      height = configSize(size.primary, screenHeight, defaultShortSide);
      break;
    case Position::Center:
      if (screenWidth >= screenHeight) {
        width = configSize(size.primary, screenWidth, defaultLongSide);
        height = configSize(size.secondary, screenHeight, defaultShortSide);
      } else {
        width = configSize(size.secondary, screenWidth, defaultShortSide);
        height = configSize(size.primary, screenHeight, defaultLongSide);
      }
      break;
  }

  width = std::clamp(width, 1, screenWidth);
  height = std::clamp(height, 1, screenHeight);
  int x = screenGeometry.x() + (screenWidth - width) / 2;
  int y = screenGeometry.y() + (screenHeight - height) / 2;
  if (position == Position::Top) {
    y = screenGeometry.top();
  } else if (position == Position::Bottom) {
    y = screenGeometry.bottom() - height + 1;
  } else if (position == Position::Left) {
    x = screenGeometry.left();
  } else if (position == Position::Right) {
    x = screenGeometry.right() - width + 1;
  }
  return {x, y, width, height};
}

void showQuickTerminal(MainWindow* window,
                       const QuickTerminalSettings& settings) {
  if (window == nullptr) {
    return;
  }
  QScreen* screen = settings.targetScreen();
  if (screen == nullptr) {
    return;
  }
  const QRect target = settings.geometry(screen->geometry());
  window->setQuickTerminalAutohide(settings.autohide);
  window->setWindowFlag(Qt::Tool, true);
  window->setWindowFlag(Qt::FramelessWindowHint, true);

  // Creates the window handle.
  window->winId();
  QWindow* handle = window->windowHandle();
  handle->setScreen(screen);

#ifdef QHOSTTY_HAS_LAYER_SHELL
  const bool layerShell =
      QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
#else
  constexpr bool layerShell = false;
#endif
  if (layerShell) {
    // For a compositor without the protocol, such as the one of GNOME.
    window->resize(target.size());
    applyLayerShell(handle, screen, target.size(), settings);
  } else {
    window->setGeometry(target);
  }
  applyWindowEffects(handle, settings);
  window->show();
  window->raise();
  window->activateWindow();
  if (TerminalTab* tab = window->currentTab();
      tab != nullptr && tab->activeTerminal() != nullptr) {
    tab->activeTerminal()->setFocus(Qt::ShortcutFocusReason);
  }
}
