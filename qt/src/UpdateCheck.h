#pragma once

#include <QDialog>
#include <QString>
#include <QUrl>

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;

namespace qhostty {

// Whether a tag such as "1.4.0-qhostty6" belongs to a release.
[[nodiscard]] bool isReleaseVersion(const QString& version);
// Both must be versions of releases.
[[nodiscard]] bool isNewerRelease(const QString& version, const QString& than);

// Asks GitHub for the latest release and shows the result. It does not
// download anything else.
class UpdateCheck final : public QDialog {
  Q_OBJECT

 public:
  explicit UpdateCheck(QString currentVersion,
                       QWidget* parent = nullptr,
                       const QUrl& source = defaultSource());

  [[nodiscard]] static QUrl defaultSource();

 private:
  void showResult(QNetworkReply* reply);

  const QString m_currentVersion;
  QNetworkAccessManager* m_network;
  QLabel* m_text;
  QPushButton* m_openRelease;
  QUrl m_release;
};

}  // namespace qhostty
