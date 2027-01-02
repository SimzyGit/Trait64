// SPDX-License-Identifier: AGPL-3.0-or-later
#include "delta_download.h"
#include "releases.h"
#include <QFile>
#include <QFutureWatcher>
#include <QtConcurrentRun>

namespace t64 {
namespace {
constexpr qint64 maxList = 4 * 1024 * 1024;
constexpr size_t maxRanges = 40;
} // namespace

DeltaDownload::~DeltaDownload() {
    *stopped_ = true;
    if (reply_) {
        disconnect(reply_, nullptr, this, nullptr);
        reply_->abort();
        reply_->deleteLater();
    }
}

void DeltaDownload::start(const QUrl &list, const QUrl &package, qint64 size, const QString &old, QFileDevice *out) {
    package_ = package;
    size_ = size;
    old_ = old;
    out_ = out;
    auto data = std::make_shared<QByteArray>();
    get(list, 0, 0, [data](const QByteArray &bytes) {
        data->append(bytes);
        return data->size() <= maxList;
    }, [this, data] { listed(*data); });
}

void DeltaDownload::get(const QUrl &url, qint64 from, qint64 to, std::function<bool(const QByteArray &)> take, std::function<void()> done, int redirects) {
    if (!trustedUpdateUrl(url) || redirects > 8)
        return end(false);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(60000);
    request.setRawHeader("User-Agent", "Trait64-Updater");
    request.setRawHeader("Accept", "application/octet-stream");
    request.setRawHeader("Accept-Encoding", "identity");
    if (to > from)
        request.setRawHeader("Range", "bytes=" + QByteArray::number(from) + '-' + QByteArray::number(to - 1));
    auto *reply = network_->get(request);
    reply_ = reply;
    // Une plage demandée, une plage reçue : un serveur qui rend tout (200) ne sert à rien ici.
    const int expected = to > from ? 206 : 200;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, take, expected] {
        const auto bytes = reply->readAll();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == expected && !take(bytes)) {
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
            reply->deleteLater();
            end(false);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, from, to, take, done, expected, redirects] {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            const auto target = reply->url().resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl());
            if (to > from)
                package_ = target; // les plages suivantes y vont droit
            return get(target, from, to, take, done, redirects + 1);
        }
        if (code != expected || reply->error() != QNetworkReply::NoError)
            return end(false);
        done();
    });
}

void DeltaDownload::listed(const QByteArray &data) {
    list_ = BlockList::parse(data, size_);
    if (!list_.valid())
        return end(false);
    // Relire l'ancien fichier octet par octet prend une demi-seconde : pas dans l'interface.
    auto *watcher = new QFutureWatcher<std::vector<qint64>>(this);
    connect(watcher, &QFutureWatcher<std::vector<qint64>>::finished, this, [this, watcher] {
        watcher->deleteLater();
        known_ = watcher->result();
        ranges_ = missingRanges(known_, list_);
        for (const auto &[from, to] : ranges_)
            missing_ += to - from;
        // Presque tout a changé : autant demander le fichier d'un coup.
        if (ranges_.size() > maxRanges || missing_ > size_ / 10 * 9)
            return end(false);
        nextRange();
    });
    watcher->setFuture(QtConcurrent::run([old = old_, list = list_, stopped = stopped_] {
        return knownBlocks(old, list, [stopped] { return stopped->load(); });
    }));
}

// Recopie de l'ancien fichier les blocs qui précèdent `end`.
bool DeltaDownload::copyUntil(qint64 end) {
    QFile old(old_);
    if (!old.open(QIODevice::ReadOnly))
        return false;
    for (; copied_ < known_.size() && qint64(copied_) * list_.block < end; ++copied_) {
        if (known_[copied_] < 0)
            continue;
        const auto bytes = old.seek(known_[copied_]) ? old.read(list_.block) : QByteArray();
        if (bytes.size() != list_.block || !out_->seek(qint64(copied_) * list_.block) || out_->write(bytes) != bytes.size())
            return false;
    }
    return true;
}

void DeltaDownload::nextRange() {
    if (next_ == ranges_.size())
        return end(copyUntil(size_));
    const auto [from, to] = ranges_[next_++];
    if (!copyUntil(from) || !out_->seek(from))
        return end(false);
    // Les blocs pris dans une plage réunie arrivent du réseau : inutile de les recopier.
    copied_ = size_t((to + list_.block - 1) / list_.block);
    auto left = std::make_shared<qint64>(to - from);
    get(package_, from, to, [this, left](const QByteArray &bytes) {
        *left -= bytes.size();
        fetched_ += bytes.size();
        if (*left < 0 || out_->write(bytes) != bytes.size())
            return false;
        emit progress(fetched_, missing_);
        return true;
    }, [this, left] { *left == 0 ? nextRange() : end(false); });
}

void DeltaDownload::end(bool rebuilt) {
    out_ = nullptr;
    emit finished(rebuilt);
}
} // namespace t64
