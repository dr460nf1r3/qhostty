#include "FramePresenter.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QtGlobal>

#if QT_CONFIG(egl)
#define EGL_NO_X11
#define MESA_EGL_NO_X11_HEADERS
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

#include <algorithm>
#include <array>
#include <cstdint>

namespace {

constexpr uint64_t invalidModifier = 0x00ffffffffffffffULL;
constexpr size_t maximumPlanes = 4;
constexpr size_t bytesPerPixel = 4;

void clearErrors(QOpenGLFunctions* gl) {
  // A lost context reports errors without end.
  constexpr int maximumErrors = 16;
  for (int count = 0; count < maximumErrors && gl->glGetError() != GL_NO_ERROR;
       ++count) {
  }
}

}  // namespace

void* FramePresenter::eglDisplay(QOpenGLContext* context) {
#if QT_CONFIG(egl)
  if (context == nullptr) {
    return nullptr;
  }
  auto* egl = context->nativeInterface<QNativeInterface::QEGLContext>();
  return egl == nullptr ? nullptr : egl->display();
#else
  Q_UNUSED(context);
  return nullptr;
#endif
}

bool FramePresenter::initialize(QOpenGLContext* context) {
  m_context = context;
  QOpenGLExtraFunctions* gl = context->extraFunctions();
  gl->glGenTextures(1, &m_texture);
  gl->glBindTexture(GL_TEXTURE_2D, m_texture);
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl->glBindTexture(GL_TEXTURE_2D, 0);
  gl->glGenFramebuffers(1, &m_framebuffer);

#if QT_CONFIG(egl)
  m_display = eglDisplay(context);
  if (m_display == nullptr) {
    return false;
  }
  const char* extensions =
      eglQueryString(static_cast<EGLDisplay>(m_display), EGL_EXTENSIONS);
  if (extensions == nullptr ||
      !QByteArray(extensions).contains("EGL_EXT_image_dma_buf_import") ||
      !context->hasExtension("GL_OES_EGL_image")) {
    return false;
  }
  m_createImage =
      reinterpret_cast<CreateImage>(eglGetProcAddress("eglCreateImageKHR"));
  m_destroyImage =
      reinterpret_cast<DestroyImage>(eglGetProcAddress("eglDestroyImageKHR"));
  m_imageTargetTexture = reinterpret_cast<ImageTargetTexture>(
      context->getProcAddress("glEGLImageTargetTexture2DOES"));
  return m_createImage != nullptr && m_destroyImage != nullptr &&
         m_imageTargetTexture != nullptr;
#else
  return false;
#endif
}

void FramePresenter::release() {
  if (m_context == nullptr) {
    return;
  }

  destroyImage();
  QOpenGLExtraFunctions* gl = m_context->extraFunctions();
  gl->glDeleteFramebuffers(1, &m_framebuffer);
  gl->glDeleteTextures(1, &m_texture);
  m_framebuffer = 0;
  m_texture = 0;
  m_size = {};
  m_dmabuf = false;
  m_context = nullptr;
  m_display = nullptr;
  m_createImage = nullptr;
  m_destroyImage = nullptr;
  m_imageTargetTexture = nullptr;
}

bool FramePresenter::update(ghostty_frame_s& frame) {
  bool shown = true;
  if (m_context != nullptr) {
    if (frame.type == GHOSTTY_FRAME_DMABUF) {
      shown = importDmabuf(frame);
    } else {
      uploadMemory(frame);
    }
  }
  ghostty_frame_free(&frame);
  return shown;
}

void FramePresenter::paint(unsigned int framebuffer, QSize size) {
  QOpenGLExtraFunctions* gl = m_context->extraFunctions();
  gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
  gl->glClearColor(0, 0, 0, 0);
  gl->glClear(GL_COLOR_BUFFER_BIT);
  if (m_size.isEmpty()) {
    return;
  }

  // Frames arrive top row first, but OpenGL rows start at the bottom, so
  // the blit flips the frame. Keep the frame at the top-left corner while
  // the size of the frame and the widget differ.
  const int width = (std::min)(m_size.width(), size.width());
  const int height = (std::min)(m_size.height(), size.height());
  gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_framebuffer);
  gl->glBlitFramebuffer(0, 0, width, height, 0, size.height(), width,
                        size.height() - height, GL_COLOR_BUFFER_BIT,
                        GL_NEAREST);
  if (width < size.width()) {
    gl->glBlitFramebuffer(width - 1, 0, width, height, width, size.height(),
                          size.width(), size.height() - height,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
  }
  gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
}

bool FramePresenter::importDmabuf(const ghostty_frame_s& frame) {
#if QT_CONFIG(egl)
  if (m_createImage == nullptr || frame.plane_count == 0 ||
      frame.plane_count > maximumPlanes) {
    return false;
  }

  static constexpr std::array<EGLint, maximumPlanes> fdKeys = {
      EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
      EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT};
  static constexpr std::array<EGLint, maximumPlanes> offsetKeys = {
      EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
      EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT};
  static constexpr std::array<EGLint, maximumPlanes> pitchKeys = {
      EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
      EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT};
  static constexpr std::array<EGLint, maximumPlanes> modifierLowKeys = {
      EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
      EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT};
  static constexpr std::array<EGLint, maximumPlanes> modifierHighKeys = {
      EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
      EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT};

  std::array<EGLint, 64> attributes = {};
  size_t count = 0;
  const auto add = [&attributes, &count](EGLint key, EGLint value) {
    attributes[count++] = key;
    attributes[count++] = value;
  };
  add(EGL_WIDTH, static_cast<EGLint>(frame.width));
  add(EGL_HEIGHT, static_cast<EGLint>(frame.height));
  add(EGL_LINUX_DRM_FOURCC_EXT, static_cast<EGLint>(frame.fourcc));
  for (uint32_t plane = 0; plane < frame.plane_count; ++plane) {
    add(fdKeys[plane], frame.fds[plane]);
    add(offsetKeys[plane], frame.offsets[plane]);
    add(pitchKeys[plane], frame.strides[plane]);
    if (frame.modifier != invalidModifier) {
      add(modifierLowKeys[plane],
          static_cast<EGLint>(frame.modifier & 0xffffffffU));
      add(modifierHighKeys[plane], static_cast<EGLint>(frame.modifier >> 32));
    }
  }
  attributes[count] = EGL_NONE;

  void* image = m_createImage(m_display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT,
                              nullptr, attributes.data());
  if (image == EGL_NO_IMAGE_KHR) {
    return false;
  }

  QOpenGLExtraFunctions* gl = m_context->extraFunctions();
  gl->glBindTexture(GL_TEXTURE_2D, m_texture);
  // Only the errors of this call count.
  clearErrors(gl);
  m_imageTargetTexture(GL_TEXTURE_2D, image);
  const bool bound = gl->glGetError() == GL_NO_ERROR;
  gl->glBindTexture(GL_TEXTURE_2D, 0);
  if (!bound) {
    m_destroyImage(m_display, image);
    return false;
  }
  destroyImage();
  m_image = image;
  m_dmabuf = true;
  return attachTexture(
      QSize(static_cast<int>(frame.width), static_cast<int>(frame.height)));
#else
  Q_UNUSED(frame);
  return false;
#endif
}

void FramePresenter::uploadMemory(const ghostty_frame_s& frame) {
  if (frame.pixels == nullptr ||
      frame.pixels_len < size_t{frame.width} * frame.height * bytesPerPixel) {
    return;
  }

  QOpenGLExtraFunctions* gl = m_context->extraFunctions();
  if (m_dmabuf) {
    // A texture that holds an EGL image cannot get new storage.
    destroyImage();
    gl->glDeleteTextures(1, &m_texture);
    gl->glGenTextures(1, &m_texture);
    m_dmabuf = false;
  }
  gl->glBindTexture(GL_TEXTURE_2D, m_texture);
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<int>(frame.width),
                   static_cast<int>(frame.height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                   frame.pixels);
  gl->glBindTexture(GL_TEXTURE_2D, 0);
  if (!attachTexture(QSize(static_cast<int>(frame.width),
                           static_cast<int>(frame.height)))) {
    qWarning("Cannot show a frame of the terminal");
  }
}

bool FramePresenter::attachTexture(QSize size) {
  QOpenGLExtraFunctions* gl = m_context->extraFunctions();
  GLint previous = 0;
  gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
  gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_framebuffer);
  gl->glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             GL_TEXTURE_2D, m_texture, 0);
  const bool complete = gl->glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) ==
                        GL_FRAMEBUFFER_COMPLETE;
  gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous));
  m_size = complete ? size : QSize();
  return complete;
}

void FramePresenter::destroyImage() {
  if (m_image != nullptr && m_destroyImage != nullptr) {
    m_destroyImage(m_display, m_image);
  }
  m_image = nullptr;
}
