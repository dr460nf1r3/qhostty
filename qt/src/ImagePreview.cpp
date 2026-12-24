#include "ImagePreview.h"

#include <QImageReader>
#include <QLabel>
#include <QMimeDatabase>
#include <QPixmap>
#include <QScreen>
#include <QToolTip>

#if defined(QHOSTTY_HAS_KIO)
#include <KFileItem>
#include <KIO/PreviewJob>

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
  if (path.isEmpty() ||
      !QMimeDatabase().mimeTypeForFile(path).name().startsWith(
          QStringLiteral("image/"))) {
    return;
  }
  m_path = path;
  m_position = globalPosition;
#if defined(QHOSTTY_HAS_KIO)
  // The job deletes itself.
  auto* job = new KIO::PreviewJob(
      KFileItemList{KFileItem(QUrl::fromLocalFile(path))}, previewSize);
  job->setDevicePixelRatio(m_popup->devicePixelRatioF());
  connect(
      job, &KIO::PreviewJob::gotPreview, this,
      [this](const KFileItem&, const QPixmap& pixmap) { showPixmap(pixmap); });
  // The thumbnails of KIO need the package kio-extras.
  connect(job, &KIO::PreviewJob::failed, this, &ImagePreview::readImage);
  m_job = job;
  job->start();
#else
  readImage();
#endif
}

void ImagePreview::readImage() {
  QImageReader reader(m_path);
  reader.setAutoTransform(true);
  const qreal ratio = m_popup->devicePixelRatioF();
  const QSize size = reader.size();
  const QSize maximum = previewSize * ratio;
  if (size.width() > maximum.width() || size.height() > maximum.height()) {
    reader.setScaledSize(size.scaled(maximum, Qt::KeepAspectRatio));
  }
  QPixmap pixmap = QPixmap::fromImageReader(&reader);
  if (!pixmap.isNull()) {
    pixmap.setDevicePixelRatio(ratio);
    showPixmap(pixmap);
  }
}

bool ImagePreview::isVisible() const {
  return m_popup->isVisible();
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
    position.setX(
        (std::max)(area.left(),
                   (std::min)(position.x(), area.right() - m_popup->width())));
  }
  m_popup->move(position);
  // The tooltip with the path would cover the preview.
  QToolTip::hideText();
  m_popup->show();
}
