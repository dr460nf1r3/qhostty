#include "BackgroundBlur.h"

#include <QByteArrayView>
#include <QGuiApplication>
#include <QHash>
#include <QPlatformSurfaceEvent>
#include <QWindow>

#include <qpa/qplatformwindow_p.h>
#include <wayland-client.h>

#include "ext-background-effect-v1-client-protocol.h"

#include <limits>

namespace qhostty {
namespace {

// Tracks the blur state of each window. Qt can destroy and create the
// wl_surface of a window at any time, so the effect object follows the
// surface signals of Qt, as in KWindowSystem.
class WaylandBlur final : public QObject {
  Q_DISABLE_COPY_MOVE(WaylandBlur)

 public:
  // Returns null without Wayland.
  static WaylandBlur* instance() {
    static WaylandBlur* blur = create();
    return blur;
  }

  ~WaylandBlur() override = default;

  void set(QWindow* window, bool enabled, const QRegion& region) {
    State& state = m_windows[window];
    state.enabled = enabled;
    state.region = region;
    track(window, state);
    install(window);
  }

  void forget(QWindow* window) {
    auto it = m_windows.find(window);
    if (it == m_windows.end()) {
      return;
    }
    resetEffect(*it);
    disconnect(it->windowDestroyed);
    disconnect(it->surfaceDestroyed);
    window->removeEventFilter(this);
    m_windows.erase(it);
  }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    auto* window = qobject_cast<QWindow*>(watched);
    if (window == nullptr) {
      return false;
    }
    if (event->type() == QEvent::Expose && window->isExposed()) {
      install(window);
    } else if (event->type() == QEvent::PlatformSurface) {
      auto it = m_windows.find(window);
      if (it == m_windows.end()) {
        return false;
      }
      if (static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() ==
          QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
        resetEffect(*it);
      } else {
        // Qt made a new platform window, which has its own signals.
        disconnect(it->surfaceDestroyed);
        it->surfaceDestroyed = {};
        track(window, *it);
      }
    }
    return false;
  }

 private:
  struct State {
    bool enabled = false;
    QRegion region;
    ext_background_effect_surface_v1* effect = nullptr;
    QMetaObject::Connection windowDestroyed;
    QMetaObject::Connection surfaceDestroyed;
  };

  explicit WaylandBlur(wl_display* display)
      : m_display(display), m_queue(wl_display_create_queue(display)) {}

  static WaylandBlur* create() {
    auto* wayland =
        qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (wayland == nullptr || wayland->display() == nullptr) {
      return nullptr;
    }
    auto* blur = new WaylandBlur(wayland->display());
    blur->setParent(qGuiApp);
    blur->bind();
    return blur;
  }

  // Binds the protocol on a private event queue, so that Qt's queue does not
  // dispatch our events.
  void bind() {
    auto* wrapper =
        static_cast<wl_display*>(wl_proxy_create_wrapper(m_display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(wrapper), m_queue);
    wl_registry* registry = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(registry, &registryListener, this);
    // The first roundtrip gets the globals, the second the capabilities.
    wl_display_roundtrip_queue(m_display, m_queue);
    wl_display_roundtrip_queue(m_display, m_queue);
    wl_registry_destroy(registry);
  }

  static void onCapabilities(void* data,
                             ext_background_effect_manager_v1*,
                             uint32_t flags) {
    static_cast<WaylandBlur*>(data)->m_capabilities = flags;
  }

  static void onGlobal(void* data,
                       wl_registry* registry,
                       uint32_t name,
                       const char* interface,
                       uint32_t) {
    if (QByteArrayView(interface) !=
        ext_background_effect_manager_v1_interface.name) {
      return;
    }
    auto* blur = static_cast<WaylandBlur*>(data);
    blur->m_manager =
        static_cast<ext_background_effect_manager_v1*>(wl_registry_bind(
            registry, name, &ext_background_effect_manager_v1_interface, 1));
    ext_background_effect_manager_v1_add_listener(blur->m_manager,
                                                  &managerListener, blur);
  }

  static void onGlobalRemove(void*, wl_registry*, uint32_t) {}

  static constexpr ext_background_effect_manager_v1_listener managerListener = {
      .capabilities = onCapabilities,
  };
  static constexpr wl_registry_listener registryListener = {
      .global = onGlobal,
      .global_remove = onGlobalRemove,
  };

  void track(QWindow* window, State& state) {
    if (!state.windowDestroyed) {
      window->installEventFilter(this);
      state.windowDestroyed = connect(window, &QObject::destroyed, this,
                                      [this, window]() { forget(window); });
    }
    if (!state.surfaceDestroyed) {
      auto* native =
          window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
      if (native != nullptr) {
        state.surfaceDestroyed = connect(
            native,
            &QNativeInterface::Private::QWaylandWindow::surfaceDestroyed, this,
            [this, window]() {
              auto it = m_windows.find(window);
              if (it != m_windows.end()) {
                resetEffect(*it);
              }
            });
      }
    }
  }

  void resetEffect(State& state) {
    if (state.effect != nullptr) {
      ext_background_effect_surface_v1_destroy(state.effect);
      state.effect = nullptr;
      wl_display_flush(m_display);
    }
  }

  void install(QWindow* window) {
    auto it = m_windows.find(window);
    if (it == m_windows.end()) {
      return;
    }
    wl_display_dispatch_queue_pending(m_display, m_queue);

    auto* native =
        window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    wl_surface* surface = native == nullptr ? nullptr : native->surface();
    const bool supported =
        m_manager != nullptr &&
        (m_capabilities & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR);
    if (surface == nullptr || !supported) {
      return;
    }

    if (!it->enabled) {
      resetEffect(*it);
      return;
    }

    if (it->effect == nullptr) {
      it->effect = ext_background_effect_manager_v1_get_background_effect(
          m_manager, surface);
    }
    auto* wayland =
        qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    wl_region* region = wl_compositor_create_region(wayland->compositor());
    for (const QRect& rect : it->region) {
      wl_region_add(region, rect.x(), rect.y(), rect.width(), rect.height());
    }
    if (it->region.isEmpty()) {
      // The compositor clips the region to the surface size.
      wl_region_add(region, 0, 0, (std::numeric_limits<int32_t>::max)(),
                    (std::numeric_limits<int32_t>::max)());
    }
    ext_background_effect_surface_v1_set_blur_region(it->effect, region);
    wl_region_destroy(region);
    wl_display_flush(m_display);
  }

  wl_display* m_display;
  wl_event_queue* m_queue;
  ext_background_effect_manager_v1* m_manager = nullptr;
  uint32_t m_capabilities = 0;
  QHash<QWindow*, State> m_windows;
};

}  // namespace

void setBackgroundBlur(QWindow* window, bool enabled, const QRegion& region) {
  if (window == nullptr || window->handle() == nullptr) {
    return;
  }
  if (WaylandBlur* blur = WaylandBlur::instance(); blur != nullptr) {
    blur->set(window, enabled, region);
  } else {
    detail::setX11Blur(window, enabled, region);
  }
}

void forgetBackgroundBlur(QWindow* window) {
  if (WaylandBlur* blur = WaylandBlur::instance();
      blur != nullptr && window != nullptr) {
    blur->forget(window);
  }
}

}  // namespace qhostty
