// SPDX-License-Identifier: AGPL-3.0-or-later
// La voix entre deux appareils, directement de l'un à l'autre : des paquets UDP chiffrés par la
// clé de l'invitation. Le relais ne sert qu'à échanger les adresses, jamais la voix.
#pragma once
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

namespace t64 {
// Un dixième de seconde de PCM 16 bits à 16 kHz, quatre fois plus court une fois compressé
// (ADPCM de l'IMA). Chaque bloc se lit seul : un paquet perdu n'abîme pas les suivants.
QByteArray packVoice(const QByteArray &pcm);
QByteArray unpackVoice(const QByteArray &packed);

class VoiceLink : public QObject {
    Q_OBJECT
  public:
    explicit VoiceLink(QObject *parent = nullptr);
    // Ouvre le port et cherche ses adresses ; `stun` vide : le réseau local seulement.
    bool start(const QString &invitation, const QString &stun = QStringLiteral("stun.cloudflare.com"));
    void meet(const QStringList &addresses); // celles que l'autre annonce
    void speak(const QByteArray &pcm);
    void stop();
    bool linked() const { return !peer_.isNull(); }
    QStringList addresses() const { return addresses_; }

    // « 192.0.2.7:5000 » ; nulle si ce n'est pas l'adresse d'une machine.
    static std::pair<QHostAddress, quint16> address(const QString &text);
    // L'adresse publique dans une réponse STUN à cette demande.
    static std::pair<QHostAddress, quint16> publicAddress(const QByteArray &reply, const QByteArray &request);

  signals:
    void addressesReady();
    void connected();
    void heard(const QByteArray &pcm);
    void lost();  // plus rien depuis dix secondes
    void failed(); // aucun chemin direct en vingt secondes

  private:
    void read();
    void knock();
    void send(char kind, const QByteArray &body, const QHostAddress &to, quint16 port);
    QUdpSocket *socket_ = nullptr;
    QTimer beat_;
    QString invitation_;
    QByteArray self_, other_, request_;
    QStringList addresses_;
    QList<std::pair<QHostAddress, quint16>> doors_;
    QHostAddress peer_;
    quint16 port_ = 0;
    quint64 count_ = 0, seen_ = 0;
    qint64 since_ = 0, last_ = 0;
};
} // namespace t64
