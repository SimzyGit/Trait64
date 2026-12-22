// SPDX-License-Identifier: AGPL-3.0-or-later
// Xfcc : le service web des serveurs d'échecs par correspondance (ICCF, SchemingMind…), défini
// par Martin Bennedik. Écrire les demandes et lire les réponses, sans réseau.
#pragma once
#include <QByteArray>
#include <QString>
#include <QVariantMap>
#include <optional>

namespace t64::xfcc {
struct Move {
    int game = 0, number = 0;
    QString san, message;
    bool resign = false, offerDraw = false, acceptDraw = false;
};
QByteArray gamesRequest(const QString &user, const QString &password);
QByteArray moveRequest(const QString &user, const QString &password, const Move &move);
QByteArray action(bool move); // l'en-tête SOAPAction
// {id, white, black, event, myTurn, hasWhite, drawOffered, message, days, hours, minutes,
// link, result, pgn}. Rien si la réponse n'est pas celle d'un serveur Xfcc.
std::optional<QVariantList> games(const QByteArray &answer);
// « Success », ou le code du refus ; vide si la réponse est illisible.
QString outcome(const QByteArray &answer);
} // namespace t64::xfcc
