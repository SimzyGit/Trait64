// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux appareils du même réseau s'échangent un paquet, une fois, sans dossier partagé ni
// serveur. Celui qui ouvre montre une adresse et un code ; l'autre prend le paquet, le fond
// avec le sien et rend le tout. Le code chiffre le paquet et ne voyage jamais : seule une
// empreinte du code figure dans la demande.
#pragma once
#include <QObject>
#include <QPointer>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTcpSocket;

namespace t64 {
// L'adresse de cet appareil sur le réseau de la maison ; vide s'il n'est relié à rien.
QString homeAddress();

class DirectLink : public QObject {
    Q_OBJECT
  public:
    struct Address {
        QString host, code;
        quint16 port = 0;
        explicit operator bool() const { return port != 0; }
    };
    explicit DirectLink(QObject *parent = nullptr);
    // « trait64:sync/192.168.1.5:41234/code » ; seules les adresses d'un réseau privé passent.
    static Address parse(const QString &link);
    // Montre `bundle` et attend la réponse dans `incoming`. Rend le lien, vide en cas d'échec.
    QString serve(const QString &address, const QString &code, const QString &bundle, const QString &incoming);
    void fetch(const Address &from, const QString &into);
    void send(const QString &bundle);
    void close();

  signals:
    void received(); // hôte : le paquet de l'autre est arrivé
    void fetched();  // invité : celui de l'hôte aussi
    void sent();
    void failed();

  private:
    struct Visit;
    void read(QTcpSocket *socket, const std::shared_ptr<Visit> &visit);
    QNetworkAccessManager *network_ = nullptr;
    QTcpServer *server_ = nullptr;
    QPointer<QNetworkReply> reply_;
    QString path_, bundle_, incoming_;
    Address other_;
};
} // namespace t64
