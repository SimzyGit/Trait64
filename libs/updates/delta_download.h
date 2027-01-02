// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "delta.h"
#include <QFileDevice>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QUrl>
#include <atomic>
#include <memory>

namespace t64 {
// Reconstitue un paquet à partir d'un ancien et des seules plages qui lui manquent. Au moindre
// doute, rend `finished(false)` : l'appelant télécharge alors le fichier entier.
class DeltaDownload : public QObject {
    Q_OBJECT
  public:
    explicit DeltaDownload(QNetworkAccessManager *network, QObject *parent = nullptr) : QObject(parent), network_(network) {}
    ~DeltaDownload() override;
    void start(const QUrl &list, const QUrl &package, qint64 size, const QString &old, QFileDevice *out);
  signals:
    void progress(qint64 done, qint64 total);
    void finished(bool rebuilt);

  private:
    // Demande une adresse, ou une plage de celle-ci ; `take` reçoit les octets au fil de l'eau.
    void get(const QUrl &url, qint64 from, qint64 to, std::function<bool(const QByteArray &)> take, std::function<void()> done, int redirects = 0);
    void listed(const QByteArray &data);
    void nextRange();
    bool copyUntil(qint64 end);
    void end(bool rebuilt);

    QNetworkAccessManager *network_;
    QPointer<QNetworkReply> reply_;
    std::shared_ptr<std::atomic_bool> stopped_ = std::make_shared<std::atomic_bool>(false);
    QUrl package_;
    QString old_;
    QFileDevice *out_ = nullptr;
    qint64 size_ = 0, fetched_ = 0, missing_ = 0;
    BlockList list_;
    std::vector<qint64> known_;
    std::vector<std::pair<qint64, qint64>> ranges_;
    size_t next_ = 0, copied_ = 0;
};
} // namespace t64
