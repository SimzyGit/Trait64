// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sealed.h"
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QtEndian>

namespace t64 {
namespace {
constexpr char kLetters[] = "abcdefghjkmnpqrstuvwxyz23456789"; // ni i, l, o, 0, 1
constexpr int kLength = 32, kNonce = 16, kTag = 32;

QByteArray hmac(const QByteArray &key, const QByteArray &data) {
    return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
}
// Une clé par usage, toutes tirées de l'invitation.
QByteArray keyFor(const QString &invitation, const char *use) { return hmac(invitation.toLatin1(), QByteArray("trait64/") + use); }

void mask(QByteArray &data, const QByteArray &key, const QByteArray &nonce) {
    for (qsizetype at = 0, block = 0; at < data.size(); at += 32, ++block) {
        QByteArray counter(8, 0);
        qToBigEndian(quint64(block), counter.data());
        const auto stream = hmac(key, nonce + counter);
        for (qsizetype i = 0; i < 32 && at + i < data.size(); ++i)
            data[at + i] = char(data[at + i] ^ stream[i]);
    }
}
} // namespace

QString freshInvitation() {
    QString code;
    for (int i = 0; i < kLength; ++i)
        code += QLatin1Char(kLetters[QRandomGenerator::system()->bounded(int(sizeof kLetters) - 1)]);
    return code;
}
QString cleanInvitation(const QString &text) {
    QString code;
    for (const auto c : text.toLower())
        if (QLatin1StringView(kLetters).contains(c))
            code += c;
        else if (!c.isSpace() && c != '-')
            return {};
    return code.size() == kLength ? code : QString();
}
QString channelOf(const QString &invitation) {
    return "t64-" + QString::fromLatin1(keyFor(invitation, "canal").toHex().left(40));
}
QByteArray seal(const QByteArray &clear, const QString &invitation) {
    QByteArray nonce(kNonce, 0);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(nonce.data()), kNonce / 4);
    auto body = clear;
    mask(body, keyFor(invitation, "secret"), nonce);
    return nonce + body + hmac(keyFor(invitation, "sceau"), nonce + body);
}
std::optional<QByteArray> unseal(const QByteArray &sealed, const QString &invitation) {
    if (sealed.size() < kNonce + kTag)
        return {};
    const auto signedPart = sealed.first(sealed.size() - kTag), tag = sealed.last(kTag);
    const auto expected = hmac(keyFor(invitation, "sceau"), signedPart);
    int difference = 0; // même durée que le sceau soit presque bon ou tout faux
    for (int i = 0; i < kTag; ++i)
        difference |= tag[i] ^ expected[i];
    if (difference)
        return {};
    auto body = signedPart.mid(kNonce);
    mask(body, keyFor(invitation, "secret"), signedPart.first(kNonce));
    return body;
}
} // namespace t64
