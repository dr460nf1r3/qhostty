#pragma once

#include <QtGlobal>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace qhostty {

// Gets a small file. The reply fails when the file has more bytes than the
// limit, or when no data comes for 15 seconds.
[[nodiscard]] QNetworkReply* startLimitedDownload(
    QNetworkAccessManager& network,
    QNetworkRequest request,
    qint64 limit);

}  // namespace qhostty
