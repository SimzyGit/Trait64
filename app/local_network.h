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
#include <QQuickStyle>

namespace t64 {
class LocalOnlyNetwork final : public QNetworkAccessManager {
public:
    using QNetworkAccessManager::QNetworkAccessManager;
    static bool allowed(const QUrl &url) {
        const auto scheme = url.scheme().toLower();
        // file://serveur/partage : Windows s'y présenterait avec le mot de passe de la session.
        if (!url.host().isEmpty() && scheme != "qrc")
            return false;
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
// Le style « Basic » de Qt, dont les étiquettes montrent un texte tel quel. Par défaut, Qt lit
// comme du HTML un nom de joueur qui en a l'air, et ouvre lui-même les images file:// sans
// passer par le gestionnaire ci-dessus.
inline void usePlainLabels() {
    QQuickStyle::setStyle("Trait64Style");
    QQuickStyle::setFallbackStyle("Basic");
}
} // namespace t64
