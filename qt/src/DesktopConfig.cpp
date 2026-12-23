#include "DesktopConfig.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>
#include <QStyleHints>

namespace qhostty {

void addDesktopCursor(DesktopConfig& config) {
  if (QGuiApplication::styleHints()->cursorFlashTime() <= 0) {
    config.defaults += "cursor-style-blink = false\n";
  }
}

void addDesktopFont(DesktopConfig& config) {
  const QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  // The setting can be an alias such as "monospace".
  config.fontFamily = QFontInfo(font).family().toUtf8();
  // Not set for a font with a size in pixels.
  if (font.pointSizeF() > 0) {
    config.defaults +=
        "font-size = " + QByteArray::number(font.pointSizeF()) + '\n';
  }
}

}  // namespace qhostty
