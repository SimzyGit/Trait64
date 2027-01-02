// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice_link.h"
#include "direct_link.h"
#include "sealed.h"
#include <QDateTime>
#include <QHostInfo>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QtEndian>
#include <algorithm>
#include <array>

namespace t64 {
namespace {
constexpr int kIdentity = 8, kHeader = kIdentity + 8 + 1, maxDoors = 6;
constexpr quint32 stunCookie = 0x2112A442;

constexpr std::array<int, 89> steps{
    7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,    23,    25,    28,    31,    34,    37,
    41,   45,   50,   55,   60,   66,   73,   80,   88,   97,   107,  118,   130,   143,   157,   173,   190,   209,
    230,  253,  279,  307,  337,  371,  408,  449,  494,  544,  598,  658,   724,   796,   876,   963,   1060,  1166,
    1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,  4026,  4428,  4871,  5358,  5894,  6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr std::array<int, 8> moves{-1, -1, -1, -1, 2, 4, 6, 8};

// L'état de l'ADPCM : le même calcul sert à écrire et à lire, les deux côtés restent d'accord.
struct Predictor {
    int value = 0, index = 0;
    qint16 advance(int code) {
        const int step = steps[size_t(index)];
        int change = step >> 3;
        for (int bit = 0; bit < 3; ++bit)
            if (code & (4 >> bit))
                change += step >> bit;
        value = std::clamp(value + (code & 8 ? -change : change), -32768, 32767);
        index = std::clamp(index + moves[size_t(code & 7)], 0, 88);
        return qint16(value);
    }
    int encode(int sample) {
        int left = sample - value, step = steps[size_t(index)], code = 0;
        if (left < 0)
            code = 8, left = -left;
        for (int bit = 4; bit; bit >>= 1, step >>= 1)
            if (left >= step)
                code |= bit, left -= step;
        advance(code);
        return code;
    }
};
} // namespace

QByteArray packVoice(const QByteArray &pcm) {
    const auto count = pcm.size() / 4 * 2; // un nombre pair d'échantillons
    if (!count)
        return {};
    const auto sample = [&](qsizetype i) { return int(qFromLittleEndian<qint16>(pcm.constData() + i * 2)); };
    Predictor state{sample(0), 0};
    // L'index de départ se règle sur l'ampleur du bloc : sans cela, son début serait étouffé.
    int widest = 0;
    for (qsizetype i = 1; i < std::min<qsizetype>(count, 32); ++i)
        widest = std::max(widest, std::abs(sample(i) - sample(i - 1)));
    while (state.index < 88 && steps[size_t(state.index)] < widest)
        ++state.index;
    QByteArray out(3 + count / 2, 0);
    qToLittleEndian(qint16(state.value), out.data());
    out[2] = char(state.index);
    for (qsizetype i = 0; i < count; ++i)
        out[3 + i / 2] = char(quint8(out[3 + i / 2]) | (state.encode(sample(i)) << (i % 2 ? 4 : 0)));
    return out;
}

QByteArray unpackVoice(const QByteArray &packed) {
    if (packed.size() < 4 || packed.size() > 4096)
        return {};
    Predictor state{qFromLittleEndian<qint16>(packed.constData()), std::clamp(int(quint8(packed[2])), 0, 88)};
    QByteArray pcm((packed.size() - 3) * 4, Qt::Uninitialized);
    for (qsizetype i = 0; i < pcm.size() / 2; ++i)
        qToLittleEndian(state.advance((quint8(packed[3 + i / 2]) >> (i % 2 ? 4 : 0)) & 15), pcm.data() + i * 2);
    return pcm;
}

VoiceLink::VoiceLink(QObject *parent) : QObject(parent) {
    beat_.setInterval(400);
    connect(&beat_, &QTimer::timeout, this, &VoiceLink::knock);
}

std::pair<QHostAddress, quint16> VoiceLink::address(const QString &text) {
    const QHostAddress host(text.section(':', 0, 0));
    const int port = text.section(':', 1).toInt();
    if (host.protocol() != QAbstractSocket::IPv4Protocol || host.isMulticast() || host.isBroadcast() ||
        host == QHostAddress::AnyIPv4 || port < 1024 || port > 65535)
        return {};
    return {host, quint16(port)};
}

std::pair<QHostAddress, quint16> VoiceLink::publicAddress(const QByteArray &reply, const QByteArray &request) {
    if (request.size() != 20 || reply.size() < 20 || qFromBigEndian<quint16>(reply.constData()) != 0x0101 ||
        reply.mid(4, 16) != request.mid(4, 16))
        return {};
    for (qsizetype at = 20; at + 4 <= reply.size();) {
        const auto type = qFromBigEndian<quint16>(reply.constData() + at), size = qFromBigEndian<quint16>(reply.constData() + at + 2);
        if (at + 4 + size > reply.size())
            break;
        const auto *value = reply.constData() + at + 4;
        if (type == 0x0020 && size >= 8 && value[1] == 1)
            return {QHostAddress(qFromBigEndian<quint32>(value + 4) ^ stunCookie),
                    quint16(qFromBigEndian<quint16>(value + 2) ^ (stunCookie >> 16))};
        at += 4 + (size + 3) / 4 * 4;
    }
    return {};
}

bool VoiceLink::start(const QString &invitation, const QString &stun) {
    stop();
    socket_ = new QUdpSocket(this);
    if (!socket_->bind(QHostAddress::AnyIPv4)) {
        stop();
        return false;
    }
    connect(socket_, &QUdpSocket::readyRead, this, &VoiceLink::read);
    invitation_ = invitation;
    self_.resize(kIdentity);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(self_.data()), kIdentity / 4);
    for (const auto &host : {homeAddress(), stun.isEmpty() ? QStringLiteral("127.0.0.1") : QString()})
        if (!host.isEmpty())
            addresses_ << QString("%1:%2").arg(host).arg(socket_->localPort());
    if (stun.isEmpty()) {
        QMetaObject::invokeMethod(this, &VoiceLink::addressesReady, Qt::QueuedConnection);
        return true;
    }
    request_.fill(0, 20);
    qToBigEndian(quint16(1), request_.data());
    qToBigEndian(stunCookie, request_.data() + 4);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(request_.data() + 8), 3);
    QHostInfo::lookupHost(stun, this, [this, socket = QPointer(socket_)](const QHostInfo &info) {
        for (const auto &host : info.addresses())
            if (socket && socket == socket_ && host.protocol() == QAbstractSocket::IPv4Protocol) {
                socket_->writeDatagram(request_, host, 3478);
                break;
            }
    });
    // Sans réponse, on annonce ce que l'on sait : deux appareils de la même maison se trouveront.
    QTimer::singleShot(2500, socket_, [this] {
        if (!request_.isEmpty()) {
            request_.clear();
            emit addressesReady();
        }
    });
    return true;
}

void VoiceLink::stop() {
    beat_.stop();
    if (socket_) {
        if (linked())
            send('x', {}, peer_, port_);
        socket_->disconnect(this);
        socket_->deleteLater();
        socket_ = nullptr;
    }
    peer_.clear();
    other_.clear();
    request_.clear();
    addresses_.clear();
    doors_.clear();
    count_ = seen_ = 0;
}

void VoiceLink::meet(const QStringList &addresses) {
    if (!socket_ || linked())
        return;
    for (const auto &text : addresses)
        if (const auto door = address(text); door.second && !doors_.contains(door) && doors_.size() < maxDoors)
            doors_ << door;
    if (doors_.isEmpty() || beat_.isActive())
        return;
    since_ = QDateTime::currentMSecsSinceEpoch();
    beat_.start();
    knock();
}

// Avant la rencontre, on frappe à toutes les portes ; ensuite, un signe de vie garde le passage
// ouvert dans les box quand personne ne parle.
void VoiceLink::knock() {
    const auto now = QDateTime::currentMSecsSinceEpoch();
    if (linked()) {
        send('k', {}, peer_, port_);
        if (now - last_ > 10000) {
            stop();
            emit lost();
        }
        return;
    }
    if (now - since_ > 20000) {
        stop();
        emit failed();
        return;
    }
    for (const auto &[host, port] : std::as_const(doors_))
        send('k', {}, host, port);
}

void VoiceLink::send(char kind, const QByteArray &body, const QHostAddress &to, quint16 port) {
    QByteArray clear = self_ + QByteArray(8, 0) + kind + body;
    qToBigEndian(++count_, clear.data() + kIdentity);
    socket_->writeDatagram(seal(clear, invitation_), to, port);
}

void VoiceLink::speak(const QByteArray &pcm) {
    if (linked())
        send('v', packVoice(pcm), peer_, port_);
}

void VoiceLink::read() {
    for (auto *socket = socket_; socket && socket == socket_ && socket->hasPendingDatagrams();) {
        const auto datagram = socket->receiveDatagram(8192);
        if (!request_.isEmpty())
            if (const auto [host, port] = publicAddress(datagram.data(), request_); port) {
                addresses_ << QString("%1:%2").arg(host.toString()).arg(port);
                request_.clear();
                emit addressesReady();
                continue;
            }
        // Ce que la clé ne scelle pas, ce que l'on a envoyé soi-même ou déjà reçu : ignoré.
        const auto clear = unseal(datagram.data(), invitation_);
        if (!clear || clear->size() < kHeader || clear->startsWith(self_))
            continue;
        const auto from = clear->first(kIdentity);
        const auto count = qFromBigEndian<quint64>(clear->constData() + kIdentity);
        if (!other_.isEmpty() && (from != other_ || count <= seen_))
            continue;
        const bool first = !linked();
        other_ = from;
        seen_ = count;
        peer_ = datagram.senderAddress(); // l'autre peut changer de réseau en route
        port_ = quint16(datagram.senderPort());
        last_ = QDateTime::currentMSecsSinceEpoch();
        const char kind = clear->at(kHeader - 1);
        if (kind == 'x') {
            other_.clear();
            stop();
            emit lost();
            return;
        }
        if (first) {
            beat_.start();
            send('k', {}, peer_, port_); // notre porte s'ouvre aussi de son côté
            emit connected();
        }
        if (kind == 'v')
            if (const auto pcm = unpackVoice(clear->mid(kHeader)); !pcm.isEmpty())
                emit heard(pcm);
    }
}
} // namespace t64
