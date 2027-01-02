// SPDX-License-Identifier: AGPL-3.0-or-later
#include "direct_link.h"
#include "sealed.h"
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace t64 {
namespace {
constexpr qint64 maxBundle = 512LL * 1024 * 1024;
constexpr int maxVisits = 8;

// Une adresse privée, ou du même réseau que cet appareil : certaines écoles distribuent des
// adresses publiques.
bool neighbour(const QHostAddress &host) {
    for (const auto &[net, bits] : {std::pair("192.168.0.0", 16), std::pair("10.0.0.0", 8), std::pair("172.16.0.0", 12), std::pair("127.0.0.0", 8)})
        if (host.isInSubnet(QHostAddress(net), bits))
            return true;
    for (const auto &interface : QNetworkInterface::allInterfaces())
        for (const auto &entry : interface.addressEntries())
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && entry.prefixLength() >= 8 && host.isInSubnet(entry.ip(), entry.prefixLength()))
                return true;
    return false;
}
} // namespace

QString homeAddress() {
    QString other;
    for (const auto &interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack) || (flags & QNetworkInterface::IsPointToPoint))
            continue;
        for (const auto &entry : interface.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal())
                continue;
            if (ip.isInSubnet(QHostAddress("192.168.0.0"), 16))
                return ip.toString();
            // Les réseaux de conteneurs vivent souvent en 172 : en dernier recours seulement.
            if (ip.isInSubnet(QHostAddress("10.0.0.0"), 8) || other.isEmpty())
                other = ip.toString();
        }
    }
    return other;
}

// Ce qu'une connexion a déjà envoyé.
struct DirectLink::Visit {
    QByteArray head;
    QFile body;
    qint64 left = -1; // ce qui reste du paquet ; -1 tant que l'en-tête n'est pas lu
};

DirectLink::DirectLink(QObject *parent) : QObject(parent) {}

DirectLink::Address DirectLink::parse(const QString &link) {
    static const QRegularExpression shape("^(?:trait64:)?sync/([0-9]{1,3}(?:\\.[0-9]{1,3}){3}):([0-9]{1,5})/([A-Za-z0-9-]+)$");
    const auto m = shape.match(link.trimmed());
    if (!m.hasMatch())
        return {};
    const QHostAddress host(m.captured(1));
    const int port = m.captured(2).toInt();
    const auto code = cleanInvitation(m.captured(3));
    if (!neighbour(host) || port < 1 || port > 65535 || code.isEmpty())
        return {};
    return {host.toString(), code, quint16(port)};
}

QString DirectLink::serve(const QString &address, const QString &code, const QString &bundle, const QString &incoming) {
    close();
    auto *server = new QTcpServer(this);
    if (address.isEmpty() || !server->listen(QHostAddress(address))) {
        delete server;
        return {};
    }
    server_ = server;
    path_ = '/' + channelOf(code);
    bundle_ = bundle;
    incoming_ = incoming;
    connect(server, &QTcpServer::newConnection, this, [this, server] {
        while (auto *socket = server->nextPendingConnection()) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            if (server->findChildren<QTcpSocket *>().size() > maxVisits) {
                socket->abort();
                continue;
            }
            auto visit = std::make_shared<Visit>();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, visit] { read(socket, visit); });
            QTimer::singleShot(120000, socket, [socket] { socket->abort(); });
        }
    });
    return QString("trait64:sync/%1:%2/%3").arg(address).arg(server->serverPort()).arg(code);
}

void DirectLink::read(QTcpSocket *socket, const std::shared_ptr<Visit> &visit) {
    const auto answer = [socket](const QByteArray &status, qint64 size = 0) {
        socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(size) + "\r\n\r\n");
    };
    const auto refuse = [&] {
        answer("404 Not Found");
        socket->disconnectFromHost();
    };
    if (visit->left < 0) {
        visit->head += socket->read(8192 - visit->head.size());
        const auto end = visit->head.indexOf("\r\n\r\n");
        if (end < 0) {
            if (visit->head.size() >= 8192)
                socket->abort();
            return;
        }
        const auto first = visit->head.left(visit->head.indexOf('\r')).split(' ');
        if (first.value(1) != path_.toLatin1())
            return refuse();
        if (first[0] == "GET") {
            auto *file = new QFile(bundle_, socket);
            if (!file->open(QIODevice::ReadOnly))
                return refuse();
            disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
            answer("200 OK", file->size());
            // Un morceau à la fois : un gros paquet ne se charge pas en mémoire.
            const auto more = [socket, file] {
                if (socket->bytesToWrite() > 1 << 18)
                    return;
                if (const auto block = file->read(1 << 18); !block.isEmpty())
                    socket->write(block);
                else if (!socket->bytesToWrite())
                    socket->disconnectFromHost();
            };
            connect(socket, &QTcpSocket::bytesWritten, file, more);
            return more();
        }
        static const QRegularExpression size("\r\ncontent-length: *([0-9]{1,12})\r\n", QRegularExpression::CaseInsensitiveOption);
        const auto length = size.match(QString::fromLatin1(visit->head.left(end + 2)));
        const qint64 wanted = length.captured(1).toLongLong();
        if (first[0] != "PUT" || wanted < 1 || wanted > maxBundle || QFile::exists(incoming_))
            return refuse();
        visit->body.setFileName(incoming_);
        if (!visit->body.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return refuse();
        const auto rest = visit->head.mid(end + 4);
        visit->head.clear();
        visit->left = wanted - visit->body.write(rest.left(wanted));
        // Coupé en route : la place se libère pour un nouvel essai.
        connect(socket, &QTcpSocket::disconnected, this, [visit] {
            if (visit->left > 0)
                visit->body.remove();
        });
    }
    while (visit->left > 0 && socket->bytesAvailable() > 0) {
        const auto block = socket->read(std::min<qint64>(visit->left, 1 << 18));
        if (visit->body.write(block) != block.size())
            return socket->abort();
        visit->left -= block.size();
    }
    if (visit->left == 0 && visit->body.isOpen()) {
        visit->body.close();
        answer("200 OK");
        socket->disconnectFromHost();
        emit received();
    }
}

void DirectLink::fetch(const Address &from, const QString &into) {
    close();
    other_ = from;
    if (!network_)
        network_ = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(QString("http://%1:%2/%3").arg(from.host).arg(from.port).arg(channelOf(from.code))));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(20000);
    auto *reply = network_->get(request);
    reply_ = reply;
    auto file = std::make_shared<QFile>(into);
    if (!file->open(QIODevice::WriteOnly)) {
        close();
        emit failed();
        return;
    }
    connect(reply, &QNetworkReply::readyRead, this, [reply, file] {
        if (file->write(reply->readAll()) < 0 || file->size() > maxBundle)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file] {
        reply->deleteLater();
        if (reply != reply_)
            return;
        reply_ = nullptr;
        file->write(reply->readAll());
        file->close();
        if (reply->error() == QNetworkReply::NoError && file->size() > 0)
            emit fetched();
        else
            emit failed();
    });
}

void DirectLink::send(const QString &bundle) {
    auto *file = new QFile(bundle);
    if (!other_ || !network_ || !file->open(QIODevice::ReadOnly)) {
        delete file;
        emit failed();
        return;
    }
    QNetworkRequest request(QUrl(QString("http://%1:%2/%3").arg(other_.host).arg(other_.port).arg(channelOf(other_.code))));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
    request.setTransferTimeout(60000);
    auto *reply = network_->put(request, file);
    file->setParent(reply);
    reply_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != reply_)
            return;
        reply_ = nullptr;
        if (reply->error() == QNetworkReply::NoError)
            emit sent();
        else
            emit failed();
    });
}

void DirectLink::close() {
    if (server_) {
        server_->close();
        server_->deleteLater();
        server_ = nullptr;
    }
    if (auto *reply = reply_.data()) {
        reply_ = nullptr;
        reply->abort();
    }
}
} // namespace t64
