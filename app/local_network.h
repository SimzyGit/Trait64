// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// L'interface n'a besoin d'aucun accès réseau : images, pièces et portraits sont locaux.
// Or un texte venu d'un PGN (nom de joueur, tournoi, commentaire) peut contenir du HTML,
// et une balise <img src="https://…"> ferait charger une image distante dès l'affichage :
// l'adresse IP de l'utilisateur partirait chez un inconnu. Le moteur QML ne lit donc que
// les ressources intégrées et les fichiers locaux ; le reste échoue sans requête.
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QQmlNetworkAccessManagerFactory>

namespace t64 {
class LocalOnlyNetwork final : public QNetworkAccessManager {
public:
    using QNetworkAccessManager::QNetworkAccessManager;
    static bool allowed(const QUrl &url) {
        const auto scheme = url.scheme().toLower();
        return scheme == "qrc" || scheme == "file" || scheme == "data" || scheme.isEmpty();
    }

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override {
        if (allowed(request.url()))
            return QNetworkAccessManager::createRequest(op, request, data);
        // Un schéma inconnu : Qt répond aussitôt par une erreur, sans toucher au réseau.
        return QNetworkAccessManager::createRequest(op, QNetworkRequest(QUrl("blocked:")), nullptr);
    }
};
class LocalOnlyNetworkFactory final : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override { return new LocalOnlyNetwork(parent); }
};
} // namespace t64
