#include "QuickTerminalDialogs.h"

#include <QDialog>
#include <QEvent>
#include <QGuiApplication>
#include <QWindow>

#ifdef QHOSTTY_HAS_LAYER_SHELL
#include <LayerShellQt/window.h>
#endif

namespace {
void moveToOverlay([[maybe_unused]] const QDialog* dialog,
                   [[maybe_unused]] QScreen* screen) {
#ifdef QHOSTTY_HAS_LAYER_SHELL
  auto* layer = LayerShellQt::Window::get(dialog->windowHandle());
  if (layer == nullptr) {
    return;
  }
  layer->setLayer(LayerShellQt::Window::LayerOverlay);
  // In the center. The default fills the screen.
  layer->setAnchors(LayerShellQt::Window::Anchors());
  layer->setKeyboardInteractivity(
      LayerShellQt::Window::KeyboardInteractivityOnDemand);
  layer->setActivateOnShow(true);
  layer->setDesiredSize(dialog->size());
  layer->setScope(QStringLiteral("qhostty-dialog"));
  layer->setScreen(screen);
#endif
}
}  // namespace

QuickTerminalDialogs::QuickTerminalDialogs(QWidget* window)
    : QObject(window), m_window(window) {
#ifdef QHOSTTY_HAS_LAYER_SHELL
  if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
    // Each terminal and each dialog can open a dialog.
    qApp->installEventFilter(this);
  }
#endif
}

bool QuickTerminalDialogs::eventFilter(QObject* watched, QEvent* event) {
  // Qt sends this event before it shows the window.
  if (event->type() == QEvent::Show && !event->spontaneous()) {
    const auto* dialog = qobject_cast<QDialog*>(watched);
    if (dialog != nullptr && dialog->windowHandle() != nullptr &&
        !dialog->testAttribute(Qt::WA_DontShowOnScreen) &&
        owns(m_window, dialog)) {
      moveToOverlay(dialog, m_window->screen());
    }
  }
  return QObject::eventFilter(watched, event);
}

bool QuickTerminalDialogs::owns(const QWidget* window, const QWidget* widget) {
  while (widget != nullptr && widget != window) {
    widget = widget->parentWidget();
  }
  return widget != nullptr;
}
