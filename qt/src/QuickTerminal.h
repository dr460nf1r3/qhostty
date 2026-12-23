#pragma once

#include <QRect>
#include <QString>

#include <cstdint>

#include <ghostty_ext.h>

class MainWindow;
class QScreen;

struct QuickTerminalSettings {
  enum class Position : std::uint8_t {
    Top,
    Bottom,
    Left,
    Right,
    Center,
  };
  enum class Screen : std::uint8_t {
    Main,
    Mouse,
  };
  enum class Layer : std::uint8_t {
    Background,
    Bottom,
    Top,
    Overlay,
  };
  enum class KeyboardInteractivity : std::uint8_t {
    None,
    OnDemand,
    Exclusive,
  };

  Position position = Position::Top;
  Screen screen = Screen::Main;
  Layer layer = Layer::Top;
  KeyboardInteractivity keyboardInteractivity = KeyboardInteractivity::OnDemand;
  ghostty_config_quick_terminal_size_s size = {};
  QString scope = QStringLiteral("qhostty-quick-terminal");
  bool autohide = false;

  [[nodiscard]] static QuickTerminalSettings fromConfig(
      ghostty_config_t config);
  [[nodiscard]] QScreen* targetScreen() const;
  [[nodiscard]] QRect geometry(const QRect& screenGeometry) const;
};

void showQuickTerminal(MainWindow* window,
                       const QuickTerminalSettings& settings);
