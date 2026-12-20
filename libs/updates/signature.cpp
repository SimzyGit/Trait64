// SPDX-License-Identifier: AGPL-3.0-or-later
#include "signature.h"
#include <QRandomGenerator>
#include <vector>
extern "C" {
#include "tweetnacl.h"
// Exigé par TweetNaCl pour créer des clés ; la vérification n'y touche pas.
void randombytes(unsigned char *bytes, unsigned long long size) {
    for (unsigned long long i = 0; i < size; ++i)
        bytes[i] = static_cast<unsigned char>(QRandomGenerator::system()->bounded(256));
}
}

namespace t64 {
namespace {
// Clé publique Ed25519 de publication ; la clé privée ne vit que dans les secrets GitHub.
QByteArray &publicKey() {
    static QByteArray key =
        QByteArray::fromHex("e7945c21b61fb4d36500b8ffa923e2283368a0c4ebf6461c181e026c826968be");
    return key;
}
} // namespace
QByteArray updatePublicKey() { return publicKey(); }
void setUpdatePublicKey(const QByteArray &key) { publicKey() = key; }
QByteArray updateSignedMessage(const QString &tag, const QString &name, const QString &sha256) {
    return ("Trait64 update\n" + tag + '\n' + name + '\n' + sha256.toLower() + '\n').toUtf8();
}
bool verifyUpdateSignature(const QString &tag, const QString &name, const QString &sha256,
                           const QByteArray &signature) {
    const auto key = publicKey();
    if (key.size() != crypto_sign_PUBLICKEYBYTES || signature.size() != crypto_sign_BYTES)
        return false;
    // TweetNaCl vérifie un message signé « signature ‖ message ».
    const auto signedMessage = signature + updateSignedMessage(tag, name, sha256);
    std::vector<unsigned char> opened(size_t(signedMessage.size()));
    unsigned long long length = 0;
    return crypto_sign_open(opened.data(), &length, reinterpret_cast<const unsigned char *>(signedMessage.constData()),
                            static_cast<unsigned long long>(signedMessage.size()),
                            reinterpret_cast<const unsigned char *>(key.constData())) == 0;
}
} // namespace t64
