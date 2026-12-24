#pragma once

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

class KJob;
class QLabel;
class QPixmap;

// A small preview of an image file next to the pointer.
class ImagePreview final : public QObject {
  Q_OBJECT

 public:
  // The widget is also the parent.
  explicit ImagePreview(QWidget* widget);
  ~ImagePreview() override;

  // Hides the preview if the path is not an image.
  void show(const QString& path, const QPoint& globalPosition);
  void hide();
  [[nodiscard]] bool isVisible() const;

 private:
  void readImage();
  void showPixmap(const QPixmap& pixmap);

  QLabel* m_popup;
  QPointer<KJob> m_job;
  QString m_path;
  QPoint m_position;
};
