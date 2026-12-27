#include "PanelBackground.h"

#include "BackgroundBlur.h"
#include "ConfigReader.h"
#include "EmbeddedTabs.h"

#include <QDockWidget>
#include <QEvent>
#include <QRegion>
#include <QScopedValueRollback>
#include <QWidget>
#include <QWindow>

#include <utility>

namespace {

void makeTransparent(QWidget* window) {
  if (!window->testAttribute(Qt::WA_TranslucentBackground)) {
    window->setAttribute(Qt::WA_TranslucentBackground);
    // It still paints its own background.
    window->setAttribute(Qt::WA_NoSystemBackground, false);
  }
}

// A host can have more than one panel in a window, and all share its blur.
QList<PanelBackground*>& allPanels() {
  static QList<PanelBackground*> panels;
  return panels;
}

}  // namespace

PanelBackground::PanelBackground(EmbeddedTabs* tabs)
    : QObject(tabs), m_tabs(tabs) {
  allPanels().append(this);
  watchAncestors();
}

PanelBackground::~PanelBackground() {
  allPanels().removeOne(this);
  updateBlur();
}

void PanelBackground::applyConfig(ghostty_config_t config) {
  m_transparent =
      qhostty::configValue<double>(config, "background-opacity").value_or(1) <
      1;
  m_blur =
      m_transparent &&
      qhostty::configValue<int16_t>(config, "background-blur").value_or(0) != 0;
  scheduleUpdate();
}

void PanelBackground::scheduleUpdate() {
  // Not at once: the host can still be creating the part, and Dolphin creates
  // a second part if its window is shown again during that time.
  if (!std::exchange(m_updatePending, true)) {
    QMetaObject::invokeMethod(this, &PanelBackground::update,
                              Qt::QueuedConnection);
  }
}

bool PanelBackground::eventFilter(QObject* watched, QEvent* event) {
  switch (event->type()) {
    case QEvent::Show:
    case QEvent::Hide:
      if (const auto* widget = qobject_cast<QWidget*>(watched);
          widget != nullptr && widget != m_tabs) {
        if (m_recreatingHost && !widget->isWindow()) {
          // The panel did not change. Dolphin would connect to the part again.
          return true;
        }
        if (event->type() == QEvent::Show && widget->isWindow() &&
            !event->spontaneous() && !m_recreatingHost) {
          // The window is not on the screen yet, so nobody sees a new one.
          update();
          break;
        }
      }
      scheduleUpdate();
      break;
    case QEvent::ParentChange:
      watchAncestors();
      scheduleUpdate();
      break;
    case QEvent::Move:
    case QEvent::Resize:
      scheduleUpdate();
      break;
    default:
      break;
  }
  return QObject::eventFilter(watched, event);
}

void PanelBackground::update() {
  m_updatePending = false;
  watchAncestors();
  // Not later than necessary: Yakuake sets the position of its window when it
  // shows the window, and a new native window would lose it. Qt shows the tabs
  // later than the panel if the host creates them while it appears.
  const QWidget* panel = m_tabs->parentWidget();
  if (m_transparent && panel != nullptr &&
      (panel->isVisible() || !m_tabs->window()->isVisible())) {
    prepareHost();
  }
  updateBlur();
}

void PanelBackground::watchAncestors() {
  for (const QPointer<QWidget>& widget : std::as_const(m_watched)) {
    if (widget != nullptr) {
      widget->removeEventFilter(this);
    }
  }
  m_watched.clear();
  for (QWidget* widget = m_tabs; widget != nullptr;
       widget = widget->isWindow() ? nullptr : widget->parentWidget()) {
    widget->installEventFilter(this);
    m_watched.append(widget);
    // An undocked panel gets its own window, and Qt creates that at once.
    if (m_transparent && qobject_cast<QDockWidget*>(widget) != nullptr) {
      makeTransparent(widget);
    }
  }
}

void PanelBackground::prepareHost() {
  QWidget* host = m_tabs->window();
  const QWindow* window = host->windowHandle();
  if (host == m_tabs || !m_tabs->hasNativeTabs()) {
    return;
  }
  if (window != nullptr && window->surfaceType() == QSurface::OpenGLSurface &&
      !window->requestedFormat().hasAlpha()) {
    // Something else in the host uses OpenGL. The terminals stay opaque.
    return;
  }
  const QScopedValueRollback<bool> recreating(m_recreatingHost, true);
  makeTransparent(host);
  qhostty::forgetBackgroundBlur(host->windowHandle());
  // Qt recreates the window of the host for OpenGL, now with transparency.
  m_tabs->mergeNativeTabs();
}

void PanelBackground::updateBlur() {
  if (!m_blur && !m_hadBlur) {
    return;
  }
  m_hadBlur = m_blur;
  QWidget* host = m_tabs->window();
  if (m_host != nullptr && m_host != host) {
    // The host moved the panel to another window.
    updateBlur(m_host);
  }
  m_host = host;
  updateBlur(host);
}

void PanelBackground::updateBlur(QWidget* host) {
  QRegion region;
  for (const PanelBackground* panel : std::as_const(allPanels())) {
    if (panel->m_tabs->window() == host) {
      region += panel->blurRegion();
    }
  }
  qhostty::setBackgroundBlur(host->windowHandle(), !region.isEmpty(), region);
  // On Wayland, the blur changes with the next frame of the window.
  host->update();
}

QRegion PanelBackground::blurRegion() const {
  const QWidget* tab = m_tabs->currentWidget();
  if (!m_blur || tab == nullptr || !tab->isVisible()) {
    return {};
  }
  return QRect(tab->mapTo(tab->window(), QPoint()), tab->size());
}
