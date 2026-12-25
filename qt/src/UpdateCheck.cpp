#include "UpdateCheck.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

#include <array>
#include <chrono>
#include <optional>
#include <utility>

namespace qhostty {

namespace {
using namespace std::chrono_literals;

constexpr std::chrono::milliseconds transferTimeout = 15s;
// The description of a release has a few kilobytes.
constexpr qint64 longestReply = 1024 * 1024;
constexpr int textColumns = 50;

using Version = std::array<uint, 4>;

std::optional<Version> parseVersion(const QString& text) {
  static const QRegularExpression pattern(QStringLiteral(
      R"(\A(\d{1,6})\.(\d{1,6})\.(\d{1,6})-qhostty(\d{1,6})\z)"));
  const QRegularExpressionMatch match = pattern.match(text);
  if (!match.hasMatch()) {
    return std::nullopt;
  }
  Version version = {};
  for (size_t index = 0; index < version.size(); ++index) {
    version.at(index) =
        match.capturedView(static_cast<int>(index) + 1).toUInt();
  }
  return version;
}
}  // namespace

bool isReleaseVersion(const QString& version) {
  return parseVersion(version).has_value();
}

bool isNewerRelease(const QString& version, const QString& than) {
  const std::optional<Version> first = parseVersion(version);
  const std::optional<Version> second = parseVersion(than);
  return first.has_value() && second.has_value() && *first > *second;
}

QUrl UpdateCheck::defaultSource() {
  return QUrl(QStringLiteral(
      "https://api.github.com/repos/dr460nf1r3/qhostty/releases/latest"));
}

UpdateCheck::UpdateCheck(QString currentVersion,
                         QWidget* parent,
                         const QUrl& source)
    : QDialog(parent),
      m_currentVersion(std::move(currentVersion)),
      m_network(new QNetworkAccessManager(this)),
      m_text(new QLabel(tr("Asking GitHub for the latest release…"), this)) {
  setObjectName(QStringLiteral("qhostty-update-check"));
  setWindowTitle(tr("Check for Updates"));
  m_text->setTextFormat(Qt::PlainText);
  m_text->setWordWrap(true);
  // The result can be longer. The window then keeps its width.
  m_text->setMinimumWidth(m_text->fontMetrics().averageCharWidth() *
                          textColumns);
  m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
  m_openRelease =
      buttons->addButton(tr("Show Release"), QDialogButtonBox::ActionRole);
  m_openRelease->setIcon(
      QIcon::fromTheme(QStringLiteral("internet-web-browser")));
  m_openRelease->hide();
  connect(m_openRelease, &QPushButton::clicked, this, [this] {
    QDesktopServices::openUrl(m_release);
    accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto* layout = new QVBoxLayout(this);
  layout->addWidget(m_text);
  layout->addWidget(buttons);
  layout->setSizeConstraint(QLayout::SetFixedSize);

  QNetworkRequest request(source);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("Qhostty"));
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setTransferTimeout(static_cast<int>(transferTimeout.count()));
  QNetworkReply* reply = m_network->get(request);
  connect(reply, &QNetworkReply::downloadProgress, reply,
          [reply](qint64 received) {
            if (received > longestReply) {
              reply->abort();
            }
          });
  connect(reply, &QNetworkReply::finished, this,
          [this, reply] { showResult(reply); });
}

void UpdateCheck::showResult(QNetworkReply* reply) {
  reply->deleteLater();
  if (reply->error() != QNetworkReply::NoError) {
    m_text->setText(
        tr("Could not get the latest release: %1").arg(reply->errorString()));
    return;
  }
  const QString latest = QJsonDocument::fromJson(reply->readAll())
                             .object()
                             .value(QStringLiteral("tag_name"))
                             .toString();
  if (!isReleaseVersion(latest)) {
    m_text->setText(tr("GitHub did not name a release."));
    return;
  }
  if (!isReleaseVersion(m_currentVersion)) {
    m_text->setText(tr("The latest release is %1. This is a development "
                       "version, so it can be older or newer.")
                        .arg(latest));
  } else if (isNewerRelease(latest, m_currentVersion)) {
    m_text->setText(tr("Qhostty %1 is available. You have %2.")
                        .arg(latest, m_currentVersion));
  } else {
    m_text->setText(tr("Qhostty %1 is up to date.").arg(m_currentVersion));
    return;
  }
  m_release = QUrl(
      QStringLiteral("https://github.com/dr460nf1r3/qhostty/releases/tag/") +
      latest);
  m_openRelease->show();
}

}  // namespace qhostty
