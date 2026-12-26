#include "LimitedDownload.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <chrono>

namespace qhostty {

namespace {
using namespace std::chrono_literals;

constexpr std::chrono::milliseconds transferTimeout = 15s;
}  // namespace

QNetworkReply* startLimitedDownload(QNetworkAccessManager& network,
                                    QNetworkRequest request,
                                    qint64 limit) {
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("Qhostty"));
  request.setTransferTimeout(static_cast<int>(transferTimeout.count()));
  QNetworkReply* reply = network.get(request);
  QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                   [reply, limit](qint64 received) {
                     if (received > limit) {
                       reply->abort();
                     }
                   });
  return reply;
}

}  // namespace qhostty
