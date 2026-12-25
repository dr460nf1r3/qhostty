#pragma once

class QPalette;
class QWidget;

namespace qhostty {

// The look of a message on top of a terminal, in the colors of the palette.
// Only for the widget, not for its children. The widget needs an object name.
void applyOverlayStyle(QWidget* widget, const QPalette& palette);

// Shows or hides a widget with a short fade. The fade follows the animation
// setting of the desktop.
void fadeIn(QWidget* widget);
void fadeOut(QWidget* widget);

}  // namespace qhostty
