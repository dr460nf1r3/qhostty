#include "InspectorWindow.h"

#include "KeyEventTranslation.h"
#include "TerminalWidget.h"

#include <QFocusEvent>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QShortcut>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

InspectorView::InspectorView(TerminalWidget* terminal, QWidget* parent)
    : QOpenGLWidget(parent),
      m_terminal(terminal),
      m_surface(terminal == nullptr ? nullptr : terminal->surface()) {
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setAttribute(Qt::WA_InputMethodEnabled, true);
  setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);
  if (terminal != nullptr) {
    connect(terminal, &TerminalWidget::surfaceClosing, this,
            &InspectorView::closeSurface);
  }
}

InspectorView::~InspectorView() {
  // The context signals its end after this destructor.
  if (context() != nullptr) {
    disconnect(context(), nullptr, this, nullptr);
  }
  cleanup();
}

void InspectorView::requestRender() {
  update();
}

void InspectorView::closeSurface() {
  cleanup();
  if (window() != nullptr) {
    window()->close();
  }
}

void InspectorView::initializeGL() {
  if (m_surface == nullptr) {
    return;
  }
  m_inspector = ghostty_surface_inspector(m_surface);
  if (m_inspector == nullptr) {
    return;
  }
  m_realized = ghostty_inspector_opengl_realize(m_inspector);
  if (!m_realized) {
    ghostty_inspector_free(m_surface);
    m_inspector = nullptr;
    return;
  }
  connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
          &InspectorView::cleanup, Qt::DirectConnection);
  syncMetrics();
}

void InspectorView::paintGL() {
  if (!m_realized || m_inspector == nullptr) {
    return;
  }
  QOpenGLFunctions* functions = context()->functions();
  functions->glClearColor(0x28 / 255.0F, 0x2C / 255.0F, 0x34 / 255.0F, 1.0F);
  functions->glClear(GL_COLOR_BUFFER_BIT);
  ghostty_inspector_opengl_render(m_inspector);
}

void InspectorView::resizeGL(int, int) {
  syncMetrics();
}

void InspectorView::keyPressEvent(QKeyEvent* event) {
  sendKey(event,
          event->isAutoRepeat() ? GHOSTTY_ACTION_REPEAT : GHOSTTY_ACTION_PRESS);
  if (!event->text().isEmpty() && m_inspector != nullptr) {
    const QByteArray text = event->text().toUtf8();
    ghostty_inspector_text(m_inspector, text.constData());
  }
  event->accept();
}

void InspectorView::keyReleaseEvent(QKeyEvent* event) {
  if (!event->isAutoRepeat()) {
    sendKey(event, GHOSTTY_ACTION_RELEASE);
  }
  event->accept();
}

void InspectorView::inputMethodEvent(QInputMethodEvent* event) {
  if (m_inspector != nullptr && !event->commitString().isEmpty()) {
    const QByteArray text = event->commitString().toUtf8();
    ghostty_inspector_text(m_inspector, text.constData());
  }
  event->accept();
}

void InspectorView::mouseMoveEvent(QMouseEvent* event) {
  if (m_inspector != nullptr) {
    ghostty_inspector_mouse_pos(m_inspector, event->position().x(),
                                event->position().y());
  }
  event->accept();
}

void InspectorView::mousePressEvent(QMouseEvent* event) {
  sendMouseButton(event, GHOSTTY_MOUSE_PRESS);
  event->accept();
}

void InspectorView::mouseReleaseEvent(QMouseEvent* event) {
  sendMouseButton(event, GHOSTTY_MOUSE_RELEASE);
  event->accept();
}

void InspectorView::wheelEvent(QWheelEvent* event) {
  if (m_inspector != nullptr) {
    const bool precise = !event->pixelDelta().isNull();
    const QPointF delta = precise ? QPointF(event->pixelDelta())
                                  : QPointF(event->angleDelta()) /
                                        QWheelEvent::DefaultDeltasPerStep;
    ghostty_inspector_mouse_scroll(m_inspector, delta.x(), delta.y(),
                                   precise ? 1 : 0);
  }
  event->accept();
}

void InspectorView::focusInEvent(QFocusEvent* event) {
  QOpenGLWidget::focusInEvent(event);
  if (m_inspector != nullptr) {
    ghostty_inspector_set_focus(m_inspector, true);
  }
}

void InspectorView::focusOutEvent(QFocusEvent* event) {
  QOpenGLWidget::focusOutEvent(event);
  if (m_inspector != nullptr) {
    ghostty_inspector_set_focus(m_inspector, false);
  }
}

void InspectorView::cleanup() {
  if (m_inspector == nullptr) {
    return;
  }
  if (m_realized && context() != nullptr && context()->isValid()) {
    makeCurrent();
    ghostty_inspector_opengl_unrealize(m_inspector);
    doneCurrent();
  }
  if (m_surface != nullptr) {
    ghostty_inspector_free(m_surface);
  }
  m_realized = false;
  m_inspector = nullptr;
  m_surface = nullptr;
}

void InspectorView::sendKey(QKeyEvent* event, ghostty_input_action_e action) {
  if (m_inspector != nullptr) {
    ghostty_inspector_key(m_inspector, action, ghosttyLogicalKey(*event),
                          ghosttyModifiers(event->modifiers()));
  }
}

void InspectorView::sendMouseButton(QMouseEvent* event,
                                    ghostty_input_mouse_state_e state) {
  if (m_inspector != nullptr) {
    ghostty_inspector_mouse_button(m_inspector, state,
                                   ghosttyMouseButton(event->button()),
                                   ghosttyModifiers(event->modifiers()));
  }
}

void InspectorView::syncMetrics() {
  if (m_inspector == nullptr) {
    return;
  }
  const qreal scale = (std::max)(1.0, devicePixelRatioF());
  ghostty_inspector_set_content_scale(m_inspector, scale, scale);
  ghostty_inspector_set_size(m_inspector, qRound(width() * scale),
                             qRound(height() * scale));
}

InspectorWindow::InspectorWindow(TerminalWidget* terminal, QWidget* parent)
    : QDialog(parent),
      m_view(new InspectorView(terminal, this)),
      m_toggleShortcut(new QShortcut(this)) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  setWindowTitle(tr("Terminal Inspector"));
  resize(840, 620);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_view);
  connect(m_toggleShortcut, &QShortcut::activated, this, &QWidget::hide);
}

void InspectorWindow::requestRender() {
  m_view->requestRender();
}

void InspectorWindow::setToggleShortcut(const QKeySequence& shortcut) {
  m_toggleShortcut->setKey(shortcut);
}
