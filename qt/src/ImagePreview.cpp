#include "ImagePreview.h"

#include <QLabel>
#include <QPixmap>
#include <QScreen>

#if defined(QHOSTTY_HAS_KIO)
#include <KFileItem>
#include <KIO/PreviewJob>

#include <QMimeDatabase>
#include <QUrl>
#endif

#include <algorithm>

namespace {
constexpr QSize previewSize(256, 256);
constexpr int pointerDistance = 16;
}  // namespace

ImagePreview::ImagePreview(QWidget* widget)
    : QObject(widget), m_popup(new QLabel(widget, Qt::ToolTip)) {
  m_popup->setObjectName(QStringLiteral("qhostty-image-preview"));
  m_popup->setAttribute(Qt::WA_ShowWithoutActivating);
  m_popup->setAttribute(Qt::WA_TransparentForMouseEvents);
  m_popup->setFrameShape(QFrame::StyledPanel);
}

ImagePreview::~ImagePreview() {
  hide();
}

void ImagePreview::show(const QString& path, const QPoint& globalPosition) {
  if (!path.isEmpty() && path == m_path) {
    return;
  }
  hide();
#if defined(QHOSTTY_HAS_KIO)
  if (path.isEmpty() || !QMimeDatabase().mimeTypeForFile(path).name().startsWith(
                            QStringLiteral("image/"))) {
    return;
  }
  m_path = path;
  m_position = globalPosition;
  // The job deletes itself.
  auto* job = new KIO::PreviewJob(
      KFileItemList{KFileItem(QUrl::fromLocalFile(path))}, previewSize);
  job->setDevicePixelRatio(m_popup->devicePixelRatioF());
  connect(job, &KIO::PreviewJob::gotPreview, this,
          [this](const KFileItem&, const QPixmap& pixmap) {
            showPixmap(pixmap);
          });
  m_job = job;
  job->start();
#else
  Q_UNUSED(globalPosition)
#endif
}

void ImagePreview::hide() {
#if defined(QHOSTTY_HAS_KIO)
  if (m_job != nullptr) {
    m_job->kill();
  }
#endif
  m_path.clear();
  m_popup->hide();
}

void ImagePreview::showPixmap(const QPixmap& pixmap) {
  m_popup->setPixmap(pixmap);
  m_popup->adjustSize();
  QPoint position = m_position + QPoint(pointerDistance, pointerDistance);
  if (const QScreen* screen = m_popup->screen()) {
    // Above the pointer if there is no space below it.
    const QRect area = screen->availableGeometry();
    if (position.y() + m_popup->height() > area.bottom()) {
      position.setY(m_position.y() - pointerDistance - m_popup->height());
    }
    position.setX((std::max)(
        area.left(),
        (std::min)(position.x(), area.right() - m_popup->width())));
  }
  m_popup->move(position);
  m_popup->show();
}
